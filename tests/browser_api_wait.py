"""明确轮询实际服务端状态，避免把异步浏览器谓词的Promise当作条件已满足。"""
import time

def wait_for_api(page, api, path, predicate, timeout=20):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        value = api(path)
        accepted = predicate(value)
        if not isinstance(accepted, bool):
            raise TypeError('接口等待条件必须返回同步布尔值')
        if accepted:
            return value
        # 同时让浏览器事件回调与草稿定时器继续运行。
        page.wait_for_timeout(100)
    raise TimeoutError('等待服务端状态达到验收条件超时：' + path)
