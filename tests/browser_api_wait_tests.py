"""防止接口条件尚未满足就关页，以及重新引入异步浏览器谓词误判。"""
import ast
from pathlib import Path
import re
import unittest
from browser_api_wait import wait_for_api

class Page:
    def __init__(self): self.polls = 0
    def wait_for_timeout(self, _): self.polls += 1

class ApiWaitTests(unittest.TestCase):
    def test_delayed_commit_does_not_pass_early(self):
        page = Page(); states = iter([{'saved':False}, {'saved':False}, {'saved':True}])
        result = wait_for_api(page, lambda _: next(states), '/fixture', lambda value: value['saved'])
        self.assertTrue(result['saved']); self.assertEqual(page.polls, 2)

    def test_non_boolean_condition_is_rejected(self):
        with self.assertRaises(TypeError):
            wait_for_api(Page(), lambda _: {}, '/fixture', lambda _: {'promise_like':True})

    def test_no_async_wait_for_function_predicates(self):
        offenders = []
        for path in Path(__file__).parent.glob('*.py'):
            for node in ast.walk(ast.parse(path.read_text(encoding='utf-8-sig'))):
                if isinstance(node, ast.Call) and isinstance(node.func, ast.Attribute) and node.func.attr == 'wait_for_function' and node.args:
                    expression = node.args[0]
                    if isinstance(expression, ast.Constant) and isinstance(expression.value, str) and re.match(r'\s*async\b', expression.value):
                        offenders.append(f'{path.name}:{node.lineno}')
        self.assertEqual(offenders, [], '异步接口轮询须使用wait_for_api，不能把Promise当成条件：' + ', '.join(offenders))

if __name__ == '__main__':
    unittest.main()
