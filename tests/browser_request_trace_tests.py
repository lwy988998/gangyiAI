"""用真实浏览器的受控网络故障验证时间线分类、容量和敏感信息边界。"""
import json
from pathlib import Path
import tempfile
import unittest
from playwright.sync_api import sync_playwright
from browser_request_trace import DraftRequestTrace, save_draft_diagnostic
from classroom_v560_fixture import launch_test_browser


class RequestTraceTests(unittest.TestCase):
    def test_browser_failures_pending_and_privacy(self):
        with sync_playwright() as runner:
            browser = launch_test_browser(runner)
            try:
                page = browser.new_page()
                page.route('http://trace.test/', lambda route: route.fulfill(body='<html></html>', content_type='text/html'))
                page.goto('http://trace.test/')
                trace = DraftRequestTrace(page, capacity=3)
                held = []

                def respond(route):
                    mode = route.request.url.split('?')[-1]
                    if mode == 'abort':
                        route.abort('failed')
                    elif mode == 'hold':
                        held.append(route)
                    else:
                        route.fulfill(status=int(mode), body='{}', content_type='application/json', headers={
                            'Server-Timing': 'draft_total;dur=5033, draft_write_wait;dur=5012, draft_secret;dur=17, '
                                             'other;desc="PRIVATE_SENTINEL"',
                        })

                page.route('**/api/deep-course/component-draft?*', respond)
                packet = dict(expectedRevision=7, contentVersion=1, trace=dict(totalChanges=9),
                              state='PRIVATE_SENTINEL', sessionId='PRIVATE_SENTINEL')

                def issue(mode):
                    # 发出请求后立刻返回，允许观察尚未收到响应的请求。
                    page.evaluate('''({mode, packet}) => {
                        window.traceDone = false;
                        fetch('/api/deep-course/component-draft?' + mode, {
                            method:'POST', headers:{'Content-Type':'application/json', 'X-Private':'PRIVATE_SENTINEL'},
                            body:JSON.stringify(packet)
                        }).then(r => r.text()).catch(() => {}).finally(() => {window.traceDone = true;});
                    }''', dict(mode=mode, packet=packet))

                for status in (409, 503):
                    issue(str(status))
                    page.wait_for_function('window.traceDone')
                    record = trace.snapshot()['requests'][-1]
                    self.assertEqual((record['status'], record['outcome']), (status, 'finished'))
                    self.assertLessEqual(record['startedMs'], record['responseMs'])
                    self.assertLessEqual(record['responseMs'], record['finishedMs'])
                    self.assertEqual(set(record['browserTimingMs']), {'requestStart', 'responseStart', 'responseEnd'})
                    self.assertEqual(record['serverTimingMs'], {'draft_total': 5033, 'draft_write_wait': 5012})
                issue('abort')
                page.wait_for_function('window.traceDone')
                self.assertEqual(trace.snapshot()['requests'][-1]['outcome'], 'failed')
                issue('hold')
                page.wait_for_timeout(50)
                self.assertEqual(len(held), 1)
                pending = trace.snapshot()
                self.assertEqual(pending['requests'][-1]['outcome'], 'pending')
                self.assertNotIn('responseMs', pending['requests'][-1])
                self.assertEqual(pending['droppedRequests'], 1)
                self.assertEqual(len(trace.pending), 1)
                self.assertNotIn('PRIVATE_SENTINEL', json.dumps(pending))
                self.assertNotIn('trace.test', json.dumps(pending))
                held.pop().abort('failed')
                page.wait_for_function('window.traceDone')
                self.assertEqual(len(trace.pending), 0)
                self.assertEqual(trace.snapshot()['callbackErrors'], 0)
            finally:
                browser.close()

    def test_failed_collection_keeps_original_error_and_timeline(self):
        class Page:
            def on(self, *_):
                pass

        trace = DraftRequestTrace(Page())
        original = TimeoutError('原始等待超时')
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)

            def unavailable():
                self.assertTrue((output / 'draft-request-timeline.json').is_file())
                raise OSError('PRIVATE_SENTINEL')

            try:
                try:
                    raise original
                except Exception:
                    self.assertTrue(save_draft_diagnostic(output, trace, {'actual': unavailable, 'status': lambda: 'waiting'}))
                    raise
            except TimeoutError as caught:
                self.assertIs(caught, original)
            report = json.loads((output / 'draft-save-diagnostic.json').read_text(encoding='utf-8'))
            self.assertEqual(report, dict(collectionErrors=['actual'], status='waiting'))
            self.assertFalse(save_draft_diagnostic(output / 'missing', trace))


if __name__ == '__main__':
    unittest.main()
