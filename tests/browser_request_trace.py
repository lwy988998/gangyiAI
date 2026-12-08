"""记录草稿请求的有限时间线，不保存正文、地址、凭据或会话标识。"""
from collections import deque
import json
import math
import re
import time
from urllib.parse import urlsplit


_DRAFT_SERVER_METRICS = {'draft_total', 'draft_db_open', 'draft_prepare', 'draft_write_wait', 'draft_write'}


class DraftRequestTrace:
    def __init__(self, page, capacity=128):
        if not 1 <= capacity <= 1024:
            raise ValueError('时间线容量须在1至1024之间')
        self.started = time.monotonic()
        self.records = deque()
        self.pending = {}
        self.marks = deque(maxlen=64)
        self.capacity = capacity
        self.sequence = self.dropped = self.errors = 0
        for event, callback in (('request', self._request), ('response', self._response),
                                ('requestfinished', self._finished), ('requestfailed', self._failed)):
            def guarded(value, callback=callback):
                try:
                    callback(value)
                except Exception:
                    # 诊断回调不能改变被测请求，也不输出可能含凭据的异常文本。
                    self.errors += 1
            page.on(event, guarded)

    def _ms(self):
        return round((time.monotonic() - self.started) * 1000, 3)

    def mark(self, name):
        # 只接受调用方给定的短标记，禁止把页面内容作为标记写入。
        if not re.fullmatch(r'[a-z0-9_-]{1,48}', name):
            raise ValueError('时间线标记格式无效')
        self.marks.append(dict(name=name, atMs=self._ms()))

    def _request(self, request):
        if request.method != 'POST' or urlsplit(request.url).path != '/api/deep-course/component-draft':
            return
        if len(self.records) == self.capacity:
            evicted = self.records.popleft()
            for key, value in list(self.pending.items()):
                if value is evicted:
                    del self.pending[key]
            self.dropped += 1
        self.sequence += 1
        record = dict(sequence=self.sequence, startedMs=self._ms(), outcome='pending')
        self.records.append(record)
        self.pending[request] = record
        try:
            packet = request.post_data_json
            record['packetReadable'] = isinstance(packet, dict)
            if isinstance(packet, dict):
                for key in ('expectedRevision', 'contentVersion'):
                    self._integer(record, key, packet.get(key))
                trace = packet.get('trace')
                if isinstance(trace, dict):
                    self._integer(record, 'totalChanges', trace.get('totalChanges'))
        except Exception:
            record['packetReadable'] = False

    @staticmethod
    def _integer(record, key, value):
        if type(value) is int and 0 <= value <= 1000000000:
            record[key] = value

    def _response(self, response):
        record = self.pending.get(response.request)
        if record is not None:
            record.update(responseMs=self._ms(), status=response.status)
            self._timing(record, response.request)
            header = response.headers.get('server-timing', '')
            stages = {}
            # 只保留本服务已知阶段的整数毫秒，不保存原始头或描述文本。
            if len(header) <= 512:
                for metric in header.split(','):
                    match = re.fullmatch(r'(draft_[a-z_]+);dur=([0-9]{1,9})', metric.strip())
                    if match and match[1] in _DRAFT_SERVER_METRICS:
                        stages[match[1]] = int(match[2])
            if stages:
                record['serverTimingMs'] = stages

    @staticmethod
    def _timing(record, request):
        try:
            timing = request.timing
            # 浏览器计时独立于Python回调排队；只保留白名单数值，-1表示尚不可用。
            record['browserTimingMs'] = {
                key: value for key in ('requestStart', 'responseStart', 'responseEnd')
                if type(value := timing.get(key)) in (int, float) and math.isfinite(value) and value >= -1
            }
        except Exception:
            record['timingUnavailable'] = True

    def _finished(self, request):
        record = self.pending.pop(request, None)
        if record is not None:
            # HTTP错误仍完成传输，不能误标为网络中断。
            record.update(finishedMs=self._ms(), outcome='finished')
            self._timing(record, request)

    def _failed(self, request):
        record = self.pending.pop(request, None)
        if record is not None:
            failure = request.failure or ''
            code = failure if re.fullmatch(r'net::ERR_[A-Z0-9_]+', failure) else 'network_failure'
            record.update(failedMs=self._ms(), outcome='failed', failure=code)
            self._timing(record, request)

    def snapshot(self):
        return dict(schemaVersion=1, clock='python_monotonic_event_observer',
                    capturedMs=self._ms(), droppedRequests=self.dropped,
                    callbackErrors=self.errors, marks=list(self.marks), requests=list(self.records))


def save_draft_diagnostic(output, trace, collectors=None):
    """先落盘已有时间线，再采现场；采集失败不得替换原异常。"""
    def write(name, value):
        try:
            (output / name).write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding='utf-8')
            return True
        except Exception:
            return False

    saved = write('draft-request-timeline.json', trace.snapshot())
    if collectors is not None:
        diagnostic = dict(collectionErrors=[])
        for name, collect in collectors.items():
            try:
                diagnostic[name] = collect()
            except Exception:
                diagnostic['collectionErrors'].append(name)
        saved = write('draft-save-diagnostic.json', diagnostic) and saved
    return saved
