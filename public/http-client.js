/* 普通 JSON 接口共用的传输层。是否重试、展示什么提示由业务页面决定。 */
(() => {
  'use strict';

  async function request(path, data, {method = 'POST', cache, fallback = '操作未完成'} = {}) {
    const options = data === undefined
      ? (cache ? {cache} : undefined)
      : {method, headers: {'Content-Type': 'application/json'}, body: JSON.stringify(data)};
    const response = await fetch(path, options);
    let value;
    try {
      value = await response.json();
    } catch (error) {
      if (response.ok) throw error;
    }
    if (!response.ok) {
      const error = new Error(value?.error || fallback);
      error.httpStatus = response.status;
      throw error;
    }
    return value;
  }

  globalThis.GangyiHttp = Object.freeze({request});
})();
