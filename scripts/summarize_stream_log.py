"""离线提取流式计时白名单；不发起请求，不导出日志正文、地址或活动标识。"""
import argparse
from collections import Counter, deque
import json
import math
from pathlib import Path
import sys


PREFIX = b'[ai-stream-cadence] '
MAX_LINE = 65536
COUNTS = ('receiveBatches', 'receivedBodyBytes', 'contentChunks', 'contentUtf8Bytes')
TIMES = ('requestElapsedMs', 'firstReceiveMs', 'firstContentMs', 'maxReceiveIdleMs',
         'maxContentGapMs', 'maxReceiveWorkMs', 'maxDecodeWorkMs', 'maxConsumerWorkMs', 'tailWaitMs')


def safe_attempt(packet):
    """不复制任意上游字段；不完整或不支持的计时结构视为无效。"""
    if not isinstance(packet, dict) or not isinstance(packet.get('cadence'), dict):
        raise ValueError('计时结构缺失')
    cadence = packet['cadence']
    if type(cadence.get('schemaVersion')) is not int or cadence['schemaVersion'] != 1:
        raise ValueError('计时版本不支持')
    values = {}
    for key in COUNTS:
        value = cadence.get(key)
        if type(value) is not int or not 0 <= value <= 2**63 - 1:
            raise ValueError('计数无效')
        values[key] = value
    for key in TIMES:
        if key not in cadence:
            raise ValueError('计时缺失')
        value = cadence[key]
        if value is not None and (type(value) not in (int, float) or not math.isfinite(value) or value < 0):
            raise ValueError('计时无效')
        values[key] = value
    result = dict(cadence=values)
    for key, maximum in (('httpStatus', 599), ('curlCode', 1000), ('requestBodyBytes', 2**63 - 1)):
        value = packet.get(key)
        if type(value) is int and 0 <= value <= maximum:
            result[key] = value
    for key in ('cancelled', 'callbackFailed', 'invalidFrame', 'doneSeen', 'lengthLimited'):
        if type(packet.get(key)) is bool:
            result[key] = packet[key]
    observations = []
    if values['contentChunks'] == 0:
        observations.append('no_content_observed')
    for metric, label in (('maxReceiveIdleMs', 'receive_wait_at_least_250ms'),
                          ('maxConsumerWorkMs', 'consumer_work_at_least_250ms'),
                          ('maxDecodeWorkMs', 'decode_work_at_least_250ms')):
        if values[metric] is not None and values[metric] >= 250:
            observations.append(label)
    result['observations'] = observations
    return result


def summarize(paths):
    attempts = deque(maxlen=128)
    total = invalid = oversized = 0
    observations = Counter()
    for source_index, path in enumerate(paths, start=1):
        with path.open('rb') as stream:
            line_number = 0
            while True:
                line = stream.readline(MAX_LINE + 1)
                if not line:
                    break
                line_number += 1
                if line_number == 1:
                    line = line.removeprefix(b'\xef\xbb\xbf')
                relevant = line.startswith(PREFIX)
                if len(line) > MAX_LINE:
                    if relevant:
                        oversized += 1
                    # 分段丢弃超长行，不将其中的正文当作另一条记录解析。
                    while not line.endswith(b'\n'):
                        line = stream.readline(MAX_LINE + 1)
                        if not line:
                            break
                    continue
                if not relevant:
                    continue
                try:
                    attempt = safe_attempt(json.loads(line[len(PREFIX):]))
                except (ValueError, TypeError, OverflowError, RecursionError):
                    invalid += 1
                    continue
                total += 1
                observations.update(attempt['observations'])
                attempts.append(dict(sourceIndex=source_index, line=line_number, attempt=total, **attempt))
    return dict(schemaVersion=1, status='recorded_attempts' if total else 'insufficient_evidence',
                sourceCount=len(paths), attemptsParsed=total, attemptsRetained=len(attempts),
                attemptsOmitted=total-len(attempts), invalidDiagnosticLines=invalid,
                oversizedDiagnosticLines=oversized, observationCounts=dict(observations), attempts=list(attempts),
                limits=['仅分析已结束的HTTP尝试，进行中的请求可能尚未写入记录',
                        '250毫秒仅为摘要筛选阈值，不是流畅度达标线',
                        '接收等待包含网络、提供方、客户端及调度，不能直接归因于模型',
                        '没有浏览器绘制计时，不代表学生实际可见延迟；零记录不代表无故障'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('logs', nargs='+', type=Path, help='按给定顺序分析的服务日志，不自动搜索档案')
    parser.add_argument('--output', type=Path, help='新建摘要JSON，拒绝覆盖已有文件')
    args = parser.parse_args()
    try:
        report = summarize(args.logs)
        if args.output:
            with args.output.open('x', encoding='utf-8') as stream:
                json.dump(report, stream, ensure_ascii=False, indent=2)
        else:
            print(json.dumps(report, ensure_ascii=False, indent=2))
    except OSError:
        print('读取日志或新建摘要失败；请检查路径、权限及输出文件是否已存在。', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
