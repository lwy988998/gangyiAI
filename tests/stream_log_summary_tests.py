"""验证离线摘要不泄漏原日志，并保留缺证、坏记录和多尝试的真实边界。"""
import copy
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest


spec = importlib.util.spec_from_file_location('stream_summary', Path(__file__).parents[1] / 'scripts/summarize_stream_log.py')
summary = importlib.util.module_from_spec(spec)
spec.loader.exec_module(summary)


def packet():
    cadence = {key: 0 for key in summary.COUNTS}
    cadence.update({key: None for key in summary.TIMES})
    cadence.update(schemaVersion=1, requestElapsedMs=5)
    return dict(cadence=cadence, httpStatus=503, activityId='PRIVATE_SENTINEL',
                receipt='PRIVATE_SENTINEL', body='PRIVATE_SENTINEL')


class StreamSummaryTests(unittest.TestCase):
    def test_multiple_attempts_filters_unknown_fields_and_preserves_missing_metrics(self):
        first = packet()
        second = copy.deepcopy(first)
        second['cadence'].update(contentChunks=3, receiveBatches=2, maxReceiveIdleMs=500,
                                 maxConsumerWorkMs=300, maxDecodeWorkMs=.1)
        second['cadence']['extra'] = 'PRIVATE_SENTINEL'
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'fixture.log'
            path.write_bytes(b'PRIVATE_SENTINEL\n' + b''.join(summary.PREFIX + json.dumps(x).encode() + b'\n' for x in (first, second)))
            report = summary.summarize([path])
        self.assertEqual(report['attemptsParsed'], 2)
        self.assertEqual(report['observationCounts'], {'no_content_observed': 1,
                         'receive_wait_at_least_250ms': 1, 'consumer_work_at_least_250ms': 1})
        self.assertIsNone(report['attempts'][0]['cadence']['maxReceiveIdleMs'])
        self.assertNotIn('PRIVATE_SENTINEL', json.dumps(report))

    def test_invalid_oversized_records_and_retention_are_explicit(self):
        valid = packet()
        encoded = summary.PREFIX + json.dumps(valid).encode() + b'\n'
        nan = copy.deepcopy(valid)
        nan['cadence']['firstContentMs'] = float('nan')
        boolean = copy.deepcopy(valid)
        boolean['cadence']['receiveBatches'] = True
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'fixture.log'
            path.write_bytes(summary.PREFIX + b'{' + b'x' * summary.MAX_LINE + encoded + b'\n' +
                             summary.PREFIX + b'{broken}\n' +
                             summary.PREFIX + json.dumps(nan).encode() + b'\n' +
                             summary.PREFIX + json.dumps(boolean).encode() + b'\n' + encoded * 130)
            report = summary.summarize([path])
        self.assertEqual(report['oversizedDiagnosticLines'], 1)
        self.assertEqual(report['invalidDiagnosticLines'], 3)
        self.assertEqual((report['attemptsParsed'], report['attemptsRetained'], report['attemptsOmitted']), (130, 128, 2))

    def test_no_diagnostic_lines_means_no_evidence(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'fixture.log'
            path.write_text('普通启动记录', encoding='utf-8')
            report = summary.summarize([path])
        self.assertEqual(report['status'], 'insufficient_evidence')
        self.assertEqual(report['attemptsParsed'], 0)


if __name__ == '__main__':
    unittest.main()
