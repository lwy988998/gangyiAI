/* AI 导师页：流式回答、Markdown 排版、复制与追问建议。 */
// 【逐行批注】 计算右侧结果并更新 (()，改变页面或请求状态。
(() => {
  // 【逐行批注】 声明前端变量 $，保存本行计算出的数据或对象。
  const $ = id => document.getElementById(id);
  // 【逐行批注】 声明前端变量 messages，保存本行计算出的数据或对象。
  const messages = $('ask-messages'), input = $('ask-question'), submit = $('ask-submit');
  // 【逐行批注】 声明前端变量 chat，保存本行计算出的数据或对象。
  const chat = window.GangyiChat;
  const attached = $('ask-material')?.dataset;
  const conversationId = attached?.conversationId || 'general';
  const conversationUrl = '/api/conversations/' + encodeURIComponent(conversationId);
  const materialContext = attached?.examQuestion ? {
    courseId: attached.courseId, examQuestion: JSON.parse(attached.examQuestion)
  } : attached?.sourceId ? {
    courseId: attached.courseId, material: { sourceId: attached.sourceId, snapshotId: attached.snapshotId }
  } : {};
  // 【逐行批注】 声明前端变量 socket，保存本行计算出的数据或对象。
  let socket = null, ready = false, knownHistory = false, historyMessages = [], lastQuestion = '';
  // 【逐行批注】 声明前端变量 trace，保存本行计算出的数据或对象。
  const trace = window.GangyiTrace?.create($('ask-agent-trace'), {variant:'inline', eyebrow:'AI 导师执行过程', collapseWhenDone:true,
    // 【逐行批注】 计算右侧结果并更新 onCancel: ()，改变页面或请求状态。
    onCancel: () => requestStop(),
    // 【逐行批注】 计算右侧结果并更新 onRetry: ()，改变页面或请求状态。
    onRetry: () => retryLast(),
  // 【逐行批注】 执行当前前端表达式：});。
  });

  // 【逐行批注】 声明前端变量 toolbar，保存本行计算出的数据或对象。
  const toolbar = document.createElement('div');
  // 【逐行批注】 计算右侧结果并更新 toolbar.className，改变页面或请求状态。
  toolbar.className = 'chat-toolbar';
  // 【逐行批注】 计算右侧结果并更新 toolbar.innerHTML，改变页面或请求状态。
  toolbar.innerHTML = '<button type="button" id="ask-clear" class="chat-copy">清除本机对话</button>' +
    // 【逐行批注】 执行当前前端表达式：'<button type="button" id="ask-stop" class="chat-copy" hidden>停止回答</button>';。
    '<button type="button" id="ask-stop" class="chat-copy" hidden>停止回答</button>';
  // 【逐行批注】 执行当前前端表达式：messages.before(toolbar);。
  messages.before(toolbar);
  // 【逐行批注】 声明前端变量 clear，保存本行计算出的数据或对象。
  const clear = $('ask-clear'), stop = $('ask-stop');
  if (attached) clear.textContent = attached.examQuestion ? '清除本题对话' : '清除本资料对话';
  // 自动滚动到最新回答时，停止入口仍与输入框相邻。
  // 【逐行批注】 执行当前前端表达式：$('ask-form').append(stop);。
  $('ask-form').append(stop);
  let retryButton, feedback;
  const draftKey = 'gy-ask-draft:' + conversationId;
  const saveDraft = () => {
    try {
      if (input.value) sessionStorage.setItem(draftKey, input.value);
      else sessionStorage.removeItem(draftKey);
    } catch (_) {}
  };
  input.addEventListener('input', saveDraft);

  function showStarters() {
    const empty = $('ask-empty');
    if (!empty || attached?.unavailable) return;
    const prompts = attached ? [
      ['梳理重点', '请按先后顺序梳理这里的关键信息。'],
      ['给点提示', '只给我第一步的提示，先别说出答案。'],
      ['检查思路', '请帮我检查这段思路，指出需要改进的地方：']
    ] : [
      ['讲清概念', '请用一个生活中的例子讲清楚这个概念：'],
      ['给点提示', '先别给答案，提示我这道题的第一步：'],
      ['检查思路', '请找出我推理中最先出错的一步：']
    ];
    const intro = window.GangyiWorkspace.createStarters(input, attached ? '从哪里开始看？' : '今天想弄懂什么？', prompts);
    intro.id = 'ask-empty';
    empty.replaceWith(intro);
  }
  const learningTools = window.GangyiWorkspace?.compactToolbar(document.querySelector('main header h1'));
  if (learningTools) {
    const main = document.querySelector('main');
    const intro = main.querySelector('header');
    const materialName = $('ask-material')?.querySelector('p span')?.textContent;
    document.querySelector('.gy-learning-title').textContent = materialName ? 'AI 导师 · ' + materialName : 'AI 导师';
    showStarters();
    input.rows = 2;
    if (!attached) input.placeholder = '输入问题、粘贴题目，或写下你的思路…';
    feedback = document.createElement('span');
    feedback.id = 'ask-feedback';
    feedback.setAttribute('role', 'status');
    feedback.textContent = attached?.unavailable ? '材料暂不可用' : '正在读取对话…';
    $('ask-form').append(feedback);
    main.classList.add('gy-ask-workspace');
    messages.tabIndex = 0;
    messages.setAttribute('aria-label', '导师对话');
    if (attached && attached.unavailable !== 'true') {
      learningTools.append(learningTools.disclose('当前学习材料', $('ask-material')));
    }
    learningTools.append(clear, learningTools.disclose('导师说明与执行过程', intro.lastElementChild, $('ask-agent-trace')));
    intro.remove();
    toolbar.remove();
    retryButton = document.createElement('button');
    retryButton.type = 'button';
    retryButton.className = 'chat-copy';
    retryButton.textContent = '重试回答';
    retryButton.hidden = true;
    retryButton.addEventListener('click', () => retryLast());
    $('ask-form').append(retryButton);
  }
  // 【逐行批注】 计算右侧结果并更新 submit.disabled，改变页面或请求状态。
  submit.disabled = true; clear.disabled = true;

  // 【逐行批注】 声明前端变量 FALLBACK_SUGGESTIONS，保存本行计算出的数据或对象。
  const FALLBACK_SUGGESTIONS = [];

  // 【逐行批注】 定义函数 addMine，封装可复用的前端行为。
  function addMine(text) {
    // 【逐行批注】 执行当前前端表达式：$('ask-empty')?.remove();。
    $('ask-empty')?.remove();
    // 【逐行批注】 声明前端变量 row，保存本行计算出的数据或对象。
    const row = document.createElement('article');
    // 【逐行批注】 计算右侧结果并更新 row.className，改变页面或请求状态。
    row.className = 'chat-row chat-row-mine';
    // 【逐行批注】 声明前端变量 bubble，保存本行计算出的数据或对象。
    const bubble = document.createElement('div');
    // 【逐行批注】 计算右侧结果并更新 bubble.className，改变页面或请求状态。
    bubble.className = 'chat-bubble chat-bubble-mine';
    // 【逐行批注】 计算右侧结果并更新 bubble.textContent，改变页面或请求状态。
    bubble.textContent = text;
    // 【逐行批注】 执行当前前端表达式：row.append(bubble);。
    row.append(bubble);
    // 【逐行批注】 执行当前前端表达式：messages.append(row);。
    messages.append(row);
    // 【逐行批注】 结束当前函数并返回结果：return row;。
    return row;
  // 【逐行批注】 结束当前前端代码块。
  }

  // 【逐行批注】 定义函数 addStatic，封装可复用的前端行为。
  function addStatic(text, mine) {
    // 【逐行批注】 判断条件 (mine) return addMine(text);，成立时执行对应逻辑。
    if (mine) return addMine(text);
    // 【逐行批注】 执行当前前端表达式：$('ask-empty')?.remove();。
    $('ask-empty')?.remove();
    // 【逐行批注】 声明前端变量 row，保存本行计算出的数据或对象。
    const row = document.createElement('article');
    // 【逐行批注】 计算右侧结果并更新 row.className，改变页面或请求状态。
    row.className = 'chat-row chat-row-ai';
    // 【逐行批注】 声明前端变量 bubble，保存本行计算出的数据或对象。
    const bubble = document.createElement('div');
    // 【逐行批注】 计算右侧结果并更新 bubble.className，改变页面或请求状态。
    bubble.className = 'chat-bubble chat-bubble-ai';
    // 【逐行批注】 声明前端变量 body，保存本行计算出的数据或对象。
    const body = document.createElement('div');
    // 【逐行批注】 计算右侧结果并更新 body.className，改变页面或请求状态。
    body.className = 'chat-body';
    // 【逐行批注】 计算右侧结果并更新 body.innerHTML，改变页面或请求状态。
    body.innerHTML = chat.renderMarkdown(text, { math: true });
    // 【逐行批注】 执行当前前端表达式：bubble.append(body);。
    bubble.append(body);
    // 【逐行批注】 执行当前前端表达式：row.append(bubble);。
    row.append(bubble);
    // 【逐行批注】 执行当前前端表达式：messages.append(row);。
    messages.append(row);
    // 【逐行批注】 结束当前函数并返回结果：return row;。
    return row;
  // 【逐行批注】 结束当前前端代码块。
  }

  // 【逐行批注】 定义函数 busy，封装可复用的前端行为。
  function busy(state) {
    // 【逐行批注】 计算右侧结果并更新 submit.disabled，改变页面或请求状态。
    submit.disabled = state || !ready;
    submit.hidden = state;
    if (feedback && !state && ready && !lastQuestion) feedback.textContent = 'Enter 发送 · Shift + Enter 换行';
    // 【逐行批注】 计算右侧结果并更新 clear.disabled，改变页面或请求状态。
    clear.disabled = state || !ready;
    // 【逐行批注】 计算右侧结果并更新 submit.textContent，改变页面或请求状态。
    submit.textContent = state ? '正在回答…' : '发送';
    // 【逐行批注】 计算右侧结果并更新 stop.hidden，改变页面或请求状态。
    stop.hidden = !state;
    // 【逐行批注】 计算右侧结果并更新 stop.disabled，改变页面或请求状态。
    stop.disabled = false;
    // 容器整体标记忙碌，读屏与样式都能看到提交中的状态。
    // 【逐行批注】 声明前端变量 form，保存本行计算出的数据或对象。
    const form = $('ask-form');
    // 【逐行批注】 判断条件 (state && typeof form?.setAttribute === 'function') form.setAttr…，成立时执行对应逻辑。
    if (state && typeof form?.setAttribute === 'function') form.setAttribute('aria-busy', 'true');
    // 【逐行批注】 当前一条件不成立时继续判断：(!state && typeof form?.removeAttribute === 'function') form.rem…。
    else if (!state && typeof form?.removeAttribute === 'function') form.removeAttribute('aria-busy');
  // 【逐行批注】 结束当前前端代码块。
  }

  // 【逐行批注】 定义函数 loadSuggestions，封装可复用的前端行为。
  async function loadSuggestions(actions, question, answer) {
    // 【逐行批注】 声明前端变量 host，保存本行计算出的数据或对象。
    const host = actions.querySelector('.chat-chips');
    // 【逐行批注】 声明前端变量 items，保存本行计算出的数据或对象。
    let items = FALLBACK_SUGGESTIONS;
    // 【逐行批注】 执行当前前端表达式：try {。
    try {
      // 【逐行批注】 声明前端变量 response，保存本行计算出的数据或对象。
      const response = await fetch('/api/ask/suggestions', { method: 'POST', headers: { 'Content-Type': 'application/json' },
        // 【逐行批注】 执行当前前端表达式：body: JSON.stringify({ question, answer }) });。
        body: JSON.stringify({ question, answer }) });
      // 【逐行批注】 判断条件 (response.ok) {，成立时执行对应逻辑。
      if (response.ok) {
        // 【逐行批注】 声明前端变量 data，保存本行计算出的数据或对象。
        const data = await response.json();
        // 【逐行批注】 声明前端变量 list，保存本行计算出的数据或对象。
        const list = (data.suggestions || []).filter(item => typeof item === 'string' && item.trim()).slice(0, 3);
        // 【逐行批注】 判断条件 (list.length) items = list;，成立时执行对应逻辑。
        if (list.length) items = list;
      // 【逐行批注】 结束当前前端代码块。
      }
    // 【逐行批注】 执行当前前端表达式：} catch (_) {}。
    } catch (_) {}
    // 【逐行批注】 计算右侧结果并更新 host.innerHTML，改变页面或请求状态。
    host.innerHTML = '';
    // 【逐行批注】 按循环规则遍历或重复处理：for (const text of items) {。
    for (const text of items) {
      // 【逐行批注】 声明前端变量 chip，保存本行计算出的数据或对象。
      const chip = document.createElement('button');
      // 【逐行批注】 计算右侧结果并更新 chip.type，改变页面或请求状态。
      chip.type = 'button';
      // 【逐行批注】 计算右侧结果并更新 chip.className，改变页面或请求状态。
      chip.className = 'chat-chip';
      // 【逐行批注】 计算右侧结果并更新 chip.textContent，改变页面或请求状态。
      chip.textContent = text;
      // 【逐行批注】 为页面事件绑定处理逻辑：chip.addEventListener('click', () => { input.value = text; input.focus(); ask(text);…。
      chip.addEventListener('click', () => ask(text, {keepDraft:true}));
      // 【逐行批注】 执行当前前端表达式：host.append(chip);。
      host.append(chip);
    // 【逐行批注】 结束当前前端代码块。
    }
  // 【逐行批注】 结束当前前端代码块。
  }

  // 【逐行批注】 定义函数 finish，封装可复用的前端行为。
  function finish(view, question, data) {
    // 【逐行批注】 计算右侧结果并更新 view.complete(()，改变页面或请求状态。
    view.complete(() => {
      // 【逐行批注】 声明前端变量 answer，保存本行计算出的数据或对象。
      const answer = view.text();
      // 【逐行批注】 判断条件 (data && data.cancelled) {，成立时执行对应逻辑。
      if (data && data.cancelled) {
        // 【逐行批注】 声明前端变量 note，保存本行计算出的数据或对象。
        const note = document.createElement('p');
        // 【逐行批注】 计算右侧结果并更新 note.className，改变页面或请求状态。
        note.className = 'chat-error';
        // 【逐行批注】 计算右侧结果并更新 note.textContent，改变页面或请求状态。
        note.textContent = '已停止，本次回答未保存。';
        // 【逐行批注】 执行当前前端表达式：view.bubble.append(note);。
        view.bubble.append(note);
        // 【逐行批注】 结束当前函数并返回结果：return;。
        return;
      // 【逐行批注】 结束当前前端代码块。
      }
      // 【逐行批注】 声明前端变量 actions，保存本行计算出的数据或对象。
      const actions = view.addActions('<button type="button" class="chat-copy">复制</button><span class="chat-chips"></span>');
      // 【逐行批注】 声明前端变量 copyButton，保存本行计算出的数据或对象。
      const copyButton = actions.querySelector('.chat-copy');
      // 【逐行批注】 为页面事件绑定处理逻辑：copyButton.addEventListener('click', async () => {。
      copyButton.addEventListener('click', async () => {
        // 【逐行批注】 计算右侧结果并更新 try { await chat.copyText(answer); copyButto…，改变页面或请求状态。
        try { await chat.copyText(answer); copyButton.textContent = '已复制'; }
        // 【逐行批注】 计算右侧结果并更新 catch (_) { copyButton.textContent，改变页面或请求状态。
        catch (_) { copyButton.textContent = '复制失败'; }
        // 【逐行批注】 计算右侧结果并更新 setTimeout(()，改变页面或请求状态。
        setTimeout(() => { copyButton.textContent = '复制'; }, 1600);
      // 【逐行批注】 执行当前前端表达式：});。
      });
      // 【逐行批注】 调用 loadSuggestions 执行页面交互或数据处理：loadSuggestions(actions, question, answer);。
      loadSuggestions(actions, question, answer);
      // 【逐行批注】 执行当前前端表达式：historyMessages.push({ role: 'user', content: question }, { role: 'assistant', content: a…。
      historyMessages.push({ role: 'user', content: question }, { role: 'assistant', content: answer });
      // 【逐行批注】 执行当前前端表达式：history.replaceState({}, '', '/ask');。
      if (!attached) history.replaceState({}, '', '/ask');
    // 【逐行批注】 执行当前前端表达式：});。
    });
  // 【逐行批注】 结束当前前端代码块。
  }

  // 【逐行批注】 定义函数 ask，封装可复用的前端行为。
  function ask(question, options = {}) {
    // 【逐行批注】 计算右侧结果并更新 question，改变页面或请求状态。
    question = String(question || '').trim();
    // 已在生成时保持当前请求，等结束后再接受新的意图。
    if (!question || !ready || socket) return;
    if (!attached && window.GangyiStudyIntent?.yesterday(question)) {
      location.assign('/review-yesterday');
      return;
    }
    // 【逐行批注】 计算右侧结果并更新 lastQuestion，改变页面或请求状态。
    lastQuestion = question;
    // 从失败步骤重试时复用同一条提问气泡，不重复追加历史。
    // 【逐行批注】 判断条件 (!options.repeat) addMine(question);，成立时执行对应逻辑。
    if (!options.repeat) addMine(question).className += ' gy-message-in';
    if (!options.repeat && !options.keepDraft) {
      input.value = '';
      saveDraft();
    }
    // 【逐行批注】 调用 busy 执行页面交互或数据处理：busy(true);。
    busy(true);
    // 【逐行批注】 声明前端变量 view，保存本行计算出的数据或对象。
    const view = chat.createAssistantView(messages, { scrollRoot: learningTools ? messages : window });
    // 【逐行批注】 声明前端变量 finished，保存本行计算出的数据或对象。
    let finished = false, received = 0, lastProgressPaint = 0;
    // 【逐行批注】 声明前端变量 live，保存本行计算出的数据或对象。
    const live = {id:'ask-live-' + Date.now(), status:'pending', purpose:'AI 导师回答', createdAt:new Date().toISOString(),
      // 【逐行批注】 调用 Date 执行页面交互或数据处理：calls:1, activity:{title:'连接 AI 导师',detail:'问题已提交，正在建立流式连接。',state:'s…。
      calls:1, activity:{title:'连接 AI 导师',detail:'问题已提交，正在建立流式连接。',state:'started',at:new Date().toISOString()}, events:[]};
    // 变值才写：状态与阶段变化立即更新，计时和接收进度由轨迹组件自行刷新。
    // 【逐行批注】 声明前端变量 paint，保存本行计算出的数据或对象。
    const paint = () => {
      live.updatedAt = new Date().toISOString();
      if (feedback) {
        const labels = {
          pending:'正在连接 AI 导师…',
          running:received ? '正在回答…' : '正在思考…',
          cancelled:'已停止回答',
          failed:'回答中断，可重试',
          ready:'回答完成，可以继续追问'
        };
        const label = stop.disabled && ['pending','running'].includes(live.status) ? '正在停止…' : labels[live.status];
        if (feedback.textContent !== label) feedback.textContent = label;
      }
      trace?.update(live);
      if (retryButton) retryButton.hidden = live.status !== 'failed';
    };
    // 【逐行批注】 调用 paint 执行页面交互或数据处理：paint();。
    paint();
    let connection;
    // 出错、主动关闭和迟到的网络事件只能结算一次，不让旧连接重置下一次提问。
    function release() {
      if (connection && socket !== connection) return;
      socket = null;
      busy(false);
      if (connection && connection.readyState !== WebSocket.CLOSED) connection.close();
    }
    function fail(message) {
      if (finished) return;
      finished = true;
      live.status = 'failed';
      live.failure = {message};
      live.activity = {title:'回答未完成', detail:message, state:'failed', at:new Date().toISOString()};
      paint();
      view.fail(message);
      release();
    }
    try {
      connection = new WebSocket((location.protocol === 'https:' ? 'wss:' : 'ws:') + '//' + location.host + '/ws/ask');
    } catch (_) {
      fail('暂时无法连接 AI 导师，请重试。');
      return;
    }
    socket = connection;
    connection.onopen = () => {
      if (finished || socket !== connection) return;
      live.status = 'running';
      live.activity = {title:'接收 AI 导师回复', detail:'回答会逐字显示。', state:'started', at:new Date().toISOString()};
      paint();
      connection.send(JSON.stringify({type:'ask', question, ...materialContext,
        ...(knownHistory ? {messages:historyMessages.slice(-8)} : {})}));
    };
    connection.onmessage = event => {
      if (finished || socket !== connection) return;
      let data;
      try { data = JSON.parse(event.data); } catch (_) {}
      if (!data || typeof data.type !== 'string') {
        fail('收到的回答格式异常，请重试。');
        return;
      }
      // 【逐行批注】 判断条件 (data.type === 'delta') {，成立时执行对应逻辑。
      if (data.type === 'delta') {
        // 【逐行批注】 执行当前前端表达式：view.receive(data);。
        view.receive(data);
        // 只记录接收进度，不把模型正文写进轨迹历史。
        // 【逐行批注】 计算右侧结果并更新 received +，改变页面或请求状态。
        received += 1;
        // 【逐行批注】 计算右侧结果并更新 live.activity，改变页面或请求状态。
        live.activity = {title:'接收 AI 导师回复',detail:'已接收 ' + received + ' 段内容，文字正在显示。',state:'started',at:new Date().toISOString()};
        // 【逐行批注】 声明前端变量 now，保存本行计算出的数据或对象。
        const now = Date.now();
        // 【逐行批注】 判断条件 (!lastProgressPaint || now - lastProgressPaint > 400) { lastProg…，成立时执行对应逻辑。
        if (!lastProgressPaint || now - lastProgressPaint > 400) { lastProgressPaint = now; paint(); }
      // 【逐行批注】 结束当前前端代码块。
      }
      // 【逐行批注】 判断条件 (data.type === 'done') { finished = true; live.status=data.cance…，成立时执行对应逻辑。
      if (data.type === 'stream_status') view.receive(data);
      if (data.type === 'done') {
        finished = true;
        live.status = data.cancelled ? 'cancelled' : 'ready';
        live.activity = {
          title:data.cancelled ? '已停止回答' : '回答已完成',
          detail:data.cancelled ? '本次回答未保存。' : '回答已完整接收。',
          state:'completed', at:new Date().toISOString()
        };
        paint();
        finish(view, question, data);
        release();
      }
      if (data.type === 'error') fail(data.message || '回答未完成，请重试。');
    };
    connection.onerror = () => fail('连接中断，请重试。');
    connection.onclose = () => fail(received ? '回答中断，已收到的内容仍可查看。' : '回答中断，本次未完成。');
  // 【逐行批注】 结束当前前端代码块。
  }

  // 连接尚未就绪时先排队，等 open 后再发送；结束状态由服务端确认，避免丢事件。
  // 【逐行批注】 定义函数 requestStop，封装可复用的前端行为。
  function requestStop() {
    // 【逐行批注】 判断条件 (!socket) return;，成立时执行对应逻辑。
    if (!socket) return;
    // 【逐行批注】 声明前端变量 connection，保存本行计算出的数据或对象。
    const connection = socket;
    // 【逐行批注】 计算右侧结果并更新 stop.disabled，改变页面或请求状态。
    stop.disabled = true;
    if (feedback) feedback.textContent = '正在停止…';
    // 【逐行批注】 声明前端变量 request，保存本行计算出的数据或对象。
    const request = () => { try { connection.send(JSON.stringify({ type: 'stop' })); } catch (_) {} };
    // 【逐行批注】 判断条件 (connection.readyState === WebSocket.OPEN) request();，成立时执行对应逻辑。
    if (connection.readyState === WebSocket.OPEN) request();
    // 【逐行批注】 为页面事件绑定处理逻辑：else if (connection.readyState === WebSocket.CONNECTING) connection.addEventListener…。
    else if (connection.readyState === WebSocket.CONNECTING) connection.addEventListener('open', request, { once: true });
  // 【逐行批注】 结束当前前端代码块。
  }
  // 轨迹里的“从失败步骤重试”复用同一问题，不重复追加提问气泡。
  // 【逐行批注】 定义函数 retryLast，封装可复用的前端行为。
  function retryLast() {
    // 【逐行批注】 判断条件 (!lastQuestion || socket) return;，成立时执行对应逻辑。
    if (!lastQuestion || socket) return;
    // 【逐行批注】 结束当前函数并返回结果：return ask(lastQuestion, { repeat: true });。
    return ask(lastQuestion, { repeat: true });
  // 【逐行批注】 结束当前前端代码块。
  }
  // 【逐行批注】 为页面事件绑定处理逻辑：stop.addEventListener('click', () => requestStop());。
  stop.addEventListener('click', () => requestStop());

  // 【逐行批注】 为页面事件绑定处理逻辑：$('ask-form').addEventListener('submit', event => { event.preventDefault(); ask(inpu…。
  $('ask-form').addEventListener('submit', event => { event.preventDefault(); ask(input.value); });
  // 【逐行批注】 为页面事件绑定处理逻辑：input.addEventListener('keydown', event => {。
  input.addEventListener('keydown', event => {
    // 【逐行批注】 判断条件 (event.key === 'Enter' && !event.shiftKey && !event.isComposing)…，成立时执行对应逻辑。
    if (event.key === 'Enter' && !event.shiftKey && !event.isComposing && event.keyCode !== 229) {
      event.preventDefault();
      if (!event.repeat && !socket) $('ask-form').requestSubmit();
    }
  // 【逐行批注】 执行当前前端表达式：});。
  });
  // 【逐行批注】 为页面事件绑定处理逻辑：clear.addEventListener('click', async () => {。
  clear.addEventListener('click', async () => {
    // 【逐行批注】 判断条件 (socket || !ready || !confirm('确定清除此电脑上的 AI 对话记录吗？')) return;，成立时执行对应逻辑。
    if (socket || !ready || !confirm(attached ? '确定清除当前学习对话吗？' : '确定清除此电脑上的 AI 对话记录吗？')) return;
    // 【逐行批注】 计算右侧结果并更新 ready，改变页面或请求状态。
    ready = false; busy(false); clear.disabled = true;
    // 【逐行批注】 执行当前前端表达式：try {。
    try {
      // 【逐行批注】 声明前端变量 response，保存本行计算出的数据或对象。
      const response = await fetch(conversationUrl, { method: 'DELETE' });
      // 【逐行批注】 判断条件 (!response.ok) throw new Error('清除失败，请重试。');，成立时执行对应逻辑。
      if (!response.ok) throw new Error('清除失败，请重试。');
      // 【逐行批注】 计算右侧结果并更新 historyMessages，改变页面或请求状态。
      historyMessages = []; knownHistory = true; messages.replaceChildren();
      // 【逐行批注】 执行当前前端表达式：messages.append(Object.assign(document.createElement('p'), { id: 'ask-empty', className: …。
      messages.append(Object.assign(document.createElement('p'), { id: 'ask-empty', className: 'chat-empty', textContent: '对话已清除。可以继续提问。' }));
      lastQuestion = '';
      if (retryButton) retryButton.hidden = true;
      if (learningTools) showStarters();
    // 【逐行批注】 调用 addStatic 执行页面交互或数据处理：} catch (error) { addStatic(error.message, false); }。
    } catch (error) { addStatic(error.message, false); }
    // 【逐行批注】 计算右侧结果并更新 finally { ready，改变页面或请求状态。
    finally { ready = true; busy(false); }
  // 【逐行批注】 执行当前前端表达式：});。
  });

  // 【逐行批注】 定义函数 load，封装可复用的前端行为。
  async function load() {
    if (attached?.unavailable) {
      input.disabled = true;
      return;
    }
    if (attached) input.placeholder = attached.examQuestion ? '例如：我看不懂题目的条件，请给我一点提示' : '例如：先讲清这份资料的重点，再解释我看不懂的地方';
    // 【逐行批注】 执行当前前端表达式：try {。
    const initial = window.gangyiInitialQuestion?.trim();
    const supplied = !attached && new URLSearchParams(location.search).get('draft');
    if (!input.value) {
      try { input.value = supplied || sessionStorage.getItem(draftKey) || ''; }
      catch (_) { input.value = supplied || ''; }
    }
    if (supplied) {
      // 外部传入的预填内容只使用一次，刷新后保留用户最新编辑的版本。
      saveDraft();
      const url = new URL(location.href);
      url.searchParams.delete('draft');
      history.replaceState(history.state, '', url);
    }
    try {
      // 【逐行批注】 声明前端变量 response，保存本行计算出的数据或对象。
      const response = await fetch(conversationUrl);
      // 【逐行批注】 判断条件 (!response.ok) throw new Error('历史记录读取失败，提问时将由服务端读取。');，成立时执行对应逻辑。
      if (!response.ok) throw new Error('历史记录读取失败，提问时将由服务端读取。');
      // 【逐行批注】 声明前端变量 data，保存本行计算出的数据或对象。
      const data = await response.json();
      // 【逐行批注】 按循环规则遍历或重复处理：for (const item of data.messages || []) {。
      for (const item of data.messages || []) {
        // 【逐行批注】 调用 addStatic 执行页面交互或数据处理：addStatic(item.text, item.role === 'user');。
        addStatic(item.text, item.role === 'user');
        // 【逐行批注】 执行当前前端表达式：historyMessages.push({ role: item.role, content: item.text });。
        historyMessages.push({ role: item.role, content: item.text });
      // 【逐行批注】 结束当前前端代码块。
      }
      // 【逐行批注】 计算右侧结果并更新 knownHistory，改变页面或请求状态。
      knownHistory = true;
    // 【逐行批注】 调用 addStatic 执行页面交互或数据处理：} catch (error) { addStatic(error.message, false); }。
    } catch (error) { addStatic(error.message, false); }
    // 【逐行批注】 计算右侧结果并更新 ready，改变页面或请求状态。
    ready = true;
    // 【逐行批注】 调用 busy 执行页面交互或数据处理：busy(false);。
    busy(false);
    // 【逐行批注】 声明前端变量 initial，保存本行计算出的数据或对象。
    if (historyMessages.length) messages.scrollTop = messages.scrollHeight;
    if (initial && historyMessages.at(-2)?.content !== initial) ask(initial, {keepDraft:true});
  // 【逐行批注】 结束当前前端代码块。
  }
  // 【逐行批注】 调用 load 执行页面交互或数据处理：load();。
  load();
// 【逐行批注】 执行当前前端表达式：})();。
})();
