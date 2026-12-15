/* 深度课堂舞台导演、紧凑三人组角色条、双向互动白板、真流式多角色气泡、逐条播报暂停/继续与静音可控原生语音。 */
(function (root) {
  'use strict';

  let ttsEnabled = false;
  let whiteboardVisibleLimit = Infinity;
  let laserTimer = 0;

  const ROLE_LABELS = {teacher: '主讲', peer: '同桌', assistant: '助教'};
  const ROLE_POOLS = {
    teacher: [
      {name: '林老师', styleTag: '严谨推演', persona: '习惯从核心定义出发，一步步板书推导出底层结论', avatarVariant: 0},
      {name: '陈老师', styleTag: '启发提问', persona: '擅长用对比问题点破关键思路，不直接剧透答案', avatarVariant: 1},
      {name: '周老师', styleTag: '图形拆解', persona: '善于把抽象规律画成结构图，直观理清条件', avatarVariant: 2},
      {name: '苏老师', styleTag: '体系串讲', persona: '关注概念前后衔接与典型边界条件辨析', avatarVariant: 3}
    ],
    peer: [
      {name: '小宇', styleTag: '直觉质疑', persona: '常替你问出“为什么不能直接这样算”的典型疑惑', avatarVariant: 0},
      {name: '阿哲', styleTag: '踩坑试错', persona: '敢于先给出常见直觉猜想，再请老师当场纠正', avatarVariant: 1},
      {name: '念念', styleTag: '跨题联想', persona: '喜欢把今天的内容和以前做过的相似题放一起比', avatarVariant: 2},
      {name: '乐乐', styleTag: '追问边界', persona: '总爱追问公式成立的前提与极端情况', avatarVariant: 3}
    ],
    assistant: [
      {name: '小墨', styleTag: '实验验证', persona: '擅长调用互动实验和生活案例验证刚才的猜想', avatarVariant: 0},
      {name: '小晴', styleTag: '清单梳理', persona: '负责把讨论提炼成易错提示与解题步骤卡', avatarVariant: 1},
      {name: '小程', styleTag: '数据推算', persona: '善于用具体数值带入验算并检查单位量纲', avatarVariant: 2},
      {name: '小禾', styleTag: '情境拓展', persona: '负责把知识点放回真实生活或跨学科场景', avatarVariant: 3}
    ]
  };

  function el(tag, text = '', className = '') {
    const node = document.createElement(tag);
    if (text) node.textContent = text;
    if (className) node.className = className;
    return node;
  }

  function svgEl(tag, attrs = {}) {
    const node = document.createElementNS('http://www.w3.org/2000/svg', tag);
    for (const [k, v] of Object.entries(attrs)) node.setAttribute(k, String(v));
    return node;
  }

  function clampPct(v) {
    return Math.round(Math.min(100, Math.max(0, Number(v) || 0)) * 100) / 100;
  }

  function pickRandomCast(excludeNames = []) {
    const excluded = new Set(excludeNames || []);
    const pick = (role, prefix, accent) => {
      const pool = ROLE_POOLS[role];
      const candidates = pool.filter(p => !excluded.has(p.name));
      const list = candidates.length ? candidates : pool;
      const chosen = list[Math.floor(Math.random() * list.length)];
      return {
        id: `${prefix}-${chosen.avatarVariant}`,
        name: chosen.name,
        role,
        styleTag: chosen.styleTag,
        persona: chosen.persona,
        avatarVariant: chosen.avatarVariant,
        accent
      };
    };
    return [
      pick('teacher', 'teacher', 'blue'),
      pick('peer', 'peer', 'teal'),
      pick('assistant', 'assistant', 'purple')
    ];
  }

  function resolveCast(savedCast) {
    if (Array.isArray(savedCast) && savedCast.length) return savedCast;
    return [
      {id: 'teacher-0', ...ROLE_POOLS.teacher[0], role: 'teacher', accent: 'blue'},
      {id: 'peer-0', ...ROLE_POOLS.peer[0], role: 'peer', accent: 'teal'},
      {id: 'assistant-0', ...ROLE_POOLS.assistant[0], role: 'assistant', accent: 'purple'}
    ];
  }

  function createAvatarSvgNode(role = 'teacher', variant = 0) {
    const palette = role === 'peer'
      ? {bg: '#ccfbf1', ring: '#0d9488', shirt: '#0f766e', hair: '#1e293b'}
      : role === 'assistant'
        ? {bg: '#ede9fe', ring: '#7c3aed', shirt: '#6d28d9', hair: '#312e81'}
        : {bg: '#dbeafe', ring: '#1d4ed8', shirt: '#1e40af', hair: '#1e293b'};
    const svg = svgEl('svg', {viewBox: '0 0 64 64', class: 'dc-avatar-svg', 'aria-hidden': 'true'});
    svg.append(svgEl('circle', {cx: 32, cy: 32, r: 30, fill: palette.bg, stroke: palette.ring, 'stroke-width': 2.5}));
    svg.append(svgEl('path', {d: 'M14 57c3-10 11-15 18-15s15 5 18 15', fill: palette.shirt}));
    svg.append(svgEl('circle', {cx: 32, cy: 27, r: 12, fill: '#fde6d2'}));
    const hairPath = Number(variant) % 2 === 0
      ? 'M20 26c0-9 5-14 12-14s12 5 12 14c-3-4-8-5-12-5s-9 1-12 5Z'
      : 'M19 28c1-11 6-16 13-16s12 5 13 16c-2-3-5-6-8-6-2 2-6 3-10 1-3 0-6 2-8 5Z';
    svg.append(svgEl('path', {d: hairPath, fill: palette.hair}));
    svg.append(svgEl('circle', {cx: 27.5, cy: 27.5, r: 1.7, fill: '#0f172a'}));
    svg.append(svgEl('circle', {cx: 36.5, cy: 27.5, r: 1.7, fill: '#0f172a'}));
    svg.append(svgEl('path', {d: 'M28 33c2.5 2 5.5 2 8 0', fill: 'none', stroke: '#9a3412', 'stroke-width': 1.8, 'stroke-linecap': 'round'}));
    if (role === 'teacher') {
      svg.append(
        svgEl('rect', {x: 23.5, y: 24.5, width: 7, height: 5.5, rx: 1.8, fill: 'none', stroke: '#1e3a8a', 'stroke-width': 1.4}),
        svgEl('rect', {x: 33.5, y: 24.5, width: 7, height: 5.5, rx: 1.8, fill: 'none', stroke: '#1e3a8a', 'stroke-width': 1.4}),
        svgEl('line', {x1: 30.5, y1: 27, x2: 33.5, y2: 27, stroke: '#1e3a8a', 'stroke-width': 1.4})
      );
    } else if (role === 'assistant') {
      svg.append(svgEl('circle', {cx: 48, cy: 48, r: 6.5, fill: '#f59e0b', stroke: '#fff', 'stroke-width': 1.5}));
      svg.append(svgEl('path', {d: 'M46 48l1.6 1.7 3-3.2', fill: 'none', stroke: '#fff', 'stroke-width': 1.5, 'stroke-linecap': 'round'}));
    } else {
      svg.append(svgEl('path', {d: 'M46 21l2.2-4 2.2 4-2.2 2Z', fill: '#0d9488'}));
    }
    return svg;
  }

  function setStageSpeakerState(host, speakerMatch = {}, stateLabel = '聆听中', opts = {}) {
    if (!host) return;
    const cards = [...host.querySelectorAll('.dc-cast-card')];
    const hasExact = cards.some(card =>
      (speakerMatch.speakerId && card.dataset.speakerId === speakerMatch.speakerId) ||
      (speakerMatch.speakerName && card.dataset.speakerName === speakerMatch.speakerName)
    );
    for (const card of cards) {
      const matched = hasExact
        ? Boolean((speakerMatch.speakerId && card.dataset.speakerId === speakerMatch.speakerId) ||
            (speakerMatch.speakerName && card.dataset.speakerName === speakerMatch.speakerName))
        : Boolean(speakerMatch.role && card.dataset.speakerRole === speakerMatch.role);
      card.classList.toggle('is-speaking', matched && opts.speaking !== false);
      card.classList.toggle('is-call-target', matched && Boolean(opts.callOnStudent));
      const badge = card.querySelector('.dc-cast-status');
      if (badge) {
        badge.textContent = matched ? stateLabel : '聆听中';
        badge.parentElement.hidden = !matched;
      }
    }
  }

  function renderStageCastBar(host, castInput, options = {}) {
    if (!host) return;
    const cast = resolveCast(castInput);
    const origin = options.castOrigin === 'ai' ? '课程专属 AI 班底' : '本课程固定三人组';
    host.hidden = false;
    host.replaceChildren();

    const header = el('div', '', 'dc-stage-cast-head');
    const titleWrap = el('div', '', 'dc-stage-cast-titlewrap');
    titleWrap.append(
      el('strong', '课堂三人组', 'dc-stage-cast-title'),
      el('span', origin, 'dc-stage-cast-origin')
    );
    const ops = el('div', '', 'dc-stage-cast-ops');

    if (options.sequencePlaying) {
      const pauseBtn = el('button', options.sequencePaused ? '继续' : '暂停', 'dc-button dc-cast-pause');
      pauseBtn.id = 'dc-cast-pause-btn';
      pauseBtn.type = 'button';
      pauseBtn.onclick = () => options.onTogglePause?.();
      ops.append(pauseBtn);
    }

    const skipBtn = el('button', '一键全显', 'dc-button dc-cast-skip');
    skipBtn.id = 'dc-cast-skip-btn';
    skipBtn.type = 'button';
    skipBtn.hidden = !options.sequencePlaying;
    skipBtn.onclick = () => options.onSkipSequence?.();

    const shuffleBtn = el('button', '换一批角色', 'dc-button dc-cast-shuffle');
    shuffleBtn.id = 'dc-cast-shuffle-btn';
    shuffleBtn.type = 'button';
    shuffleBtn.disabled = Boolean(options.busy);
    shuffleBtn.title = '更换本课程的三人组并持久化保存';
    shuffleBtn.onclick = () => options.onShuffleCast?.();

    ops.append(skipBtn, shuffleBtn);
    header.append(titleWrap, ops);
    host.append(header);

    if (options.welcomeNote) {
      const note = el('p', options.welcomeNote, 'dc-stage-welcome');
      note.setAttribute('role', 'status');
      host.append(note);
    }

    const grid = el('div', '', 'dc-cast-grid');
    for (const member of cast) {
      const role = member.role || 'teacher';
      const card = el('button', '', `dc-cast-card role-${role}${options.selectedSpeakerId === member.id ? ' is-selected-target' : ''}`);
      card.type = 'button';
      card.setAttribute('aria-pressed', String(card.classList.contains('is-selected-target')));
      card.dataset.speakerId = member.id || role;
      card.dataset.speakerName = member.name || ROLE_LABELS[role] || '角色';
      card.dataset.speakerRole = role;
      const tip = `${member.name || ROLE_LABELS[role]}（${ROLE_LABELS[role] || '角色'}${member.styleTag ? ' · ' + member.styleTag : ''}）\n${member.persona || ''}\n点击直接向 TA 定向提问`;
      card.title = tip;
      card.setAttribute('aria-label', `向${member.name || ROLE_LABELS[role]}提问：${member.persona || ''}`);

      const avatarWrap = el('div', '', 'dc-cast-avatar');
      avatarWrap.append(createAvatarSvgNode(role, member.avatarVariant || 0));

      const info = el('div', '', 'dc-cast-info');
      const nameRow = el('div', '', 'dc-cast-namerow');
      nameRow.append(
        el('strong', member.name || ROLE_LABELS[role], 'dc-cast-name'),
        el('span', ROLE_LABELS[role] || '角色', 'dc-cast-rolebadge')
      );
      const statusRow = el('div', '', 'dc-cast-statusrow');
      statusRow.hidden = true;
      statusRow.append(el('span', '聆听中', 'dc-cast-status'));

      info.append(nameRow, statusRow);
      card.append(avatarWrap, info);
      card.onclick = () => options.onSelectSpeaker?.(member);
      grid.append(card);
    }
    host.append(grid);
  }

  function isTtsEnabled() {
    return ttsEnabled;
  }

  function setTtsEnabled(enabled) {
    ttsEnabled = Boolean(enabled);
    if (!ttsEnabled && root.speechSynthesis) {
      try { root.speechSynthesis.cancel(); } catch (_) {}
    }
    return ttsEnabled;
  }

  function speak(text, role = 'teacher', onDone = null) {
    if (!ttsEnabled || !text || !root.speechSynthesis || typeof SpeechSynthesisUtterance === 'undefined') {
      if (onDone) onDone(false);
      return false;
    }
    try {
      root.speechSynthesis.cancel();
      const utter = new SpeechSynthesisUtterance(String(text).slice(0, 600));
      utter.lang = 'zh-CN';
      utter.rate = role === 'peer' ? 1.07 : role === 'assistant' ? 1.02 : 0.96;
      utter.pitch = role === 'peer' ? 1.15 : role === 'assistant' ? 1.05 : 0.92;
      let finished = false;
      const doneOnce = () => {
        if (finished) return;
        finished = true;
        onDone?.(true);
      };
      utter.onend = doneOnce;
      utter.onerror = doneOnce;
      root.speechSynthesis.speak(utter);
      setTimeout(doneOnce, Math.min(14000, Math.max(2500, String(text).length * 240)));
      return true;
    } catch (_) {
      if (onDone) onDone(false);
      return false;
    }
  }

  function renderLatexOrText(container, raw) {
    const text = String(raw || '');
    if (root.katex?.render && (text.includes('$') || text.includes('\\'))) {
      try {
        const cleaned = text.replace(/^\$\$|\$\$$/g, '').replace(/^\$|\$$/g, '');
        root.katex.render(cleaned, container, {throwOnError: false, displayMode: false});
        return;
      } catch (_) {}
    }
    container.textContent = text;
  }

  const WB_COLORS = [
    {hex: '#2563eb', label: '蓝'},
    {hex: '#dc2626', label: '红'},
    {hex: '#059669', label: '绿'},
    {hex: '#d97706', label: '橙'}
  ];

  function highlightWhiteboardStep(container, stepId) {
    if (!container || !stepId) return;
    for (const node of container.querySelectorAll('.dc-wb-node.is-highlighted, .dc-wb-step-list li.is-highlighted')) {
      node.classList.remove('is-highlighted');
    }
    const target = container.querySelector(`.dc-wb-node[data-wb-step-id="${CSS.escape(stepId)}"]`);
    if (target) {
      target.classList.add('is-highlighted');
      target.scrollIntoView?.({block: 'nearest', behavior: 'smooth'});
      setTimeout(() => target.classList.remove('is-highlighted'), 4000);
    }
    const li = container.querySelector(`.dc-wb-step-list li[data-wb-step-id="${CSS.escape(stepId)}"]`);
    if (li) {
      li.classList.add('is-highlighted');
      setTimeout(() => li.classList.remove('is-highlighted'), 4000);
    }
  }

  function renderWhiteboardPanel(container, whiteboard, options = {}) {
    if (!container) return null;
    const prevState = container.__wbUiState || {tool: 'browse', color: '#2563eb'};
    container.__wbUiState = prevState;

    const wb = whiteboard && typeof whiteboard === 'object' ? whiteboard : {title: '互动推导白板', steps: []};
    const steps = Array.isArray(wb.steps) ? wb.steps : [];
    const baseAnnotations = options.annotations || wb.annotations || {};
    const annotations = {
      strokes: Array.isArray(baseAnnotations.strokes) ? JSON.parse(JSON.stringify(baseAnnotations.strokes)) : [],
      notes: Array.isArray(baseAnnotations.notes) ? JSON.parse(JSON.stringify(baseAnnotations.notes)) : []
    };

    container.replaceChildren();
    const wrap = el('section', '', 'dc-whiteboard-panel');
    wrap.id = 'dc-whiteboard-panel';

    const head = el('div', '', 'dc-wb-head');
    head.append(el('h2', wb.title || '互动推导白板'));
    const controls = el('div', '', 'dc-wb-controls');
    const maxCount = Math.min(whiteboardVisibleLimit, steps.length);

    const prevBtn = el('button', '上一步', 'dc-button dc-wb-mini');
    prevBtn.type = 'button';
    prevBtn.disabled = maxCount <= 1;
    prevBtn.onclick = () => {
      whiteboardVisibleLimit = Math.max(1, maxCount - 1);
      renderWhiteboardPanel(container, wb, {...options, annotations});
    };
    const nextBtn = el('button', '下一步', 'dc-button dc-wb-mini');
    nextBtn.type = 'button';
    nextBtn.disabled = maxCount >= steps.length;
    nextBtn.onclick = () => {
      whiteboardVisibleLimit = Math.min(steps.length, maxCount + 1);
      renderWhiteboardPanel(container, wb, {...options, annotations});
    };
    const allBtn = el('button', '全显', 'dc-button dc-wb-mini');
    allBtn.type = 'button';
    allBtn.disabled = maxCount >= steps.length;
    allBtn.onclick = () => {
      whiteboardVisibleLimit = Infinity;
      renderWhiteboardPanel(container, wb, {...options, annotations});
    };
    const stepInfo = el('span', wb.lectureExcerpt ? '讲义摘录' : steps.length ? `${maxCount}/${steps.length} 步` : '可随时涂画/记便签', 'dc-wb-counter');
    controls.append(stepInfo);
    if (!wb.lectureExcerpt && steps.length) controls.append(prevBtn, nextBtn, allBtn);
    head.append(controls);
    wrap.append(head);

    const toolBar = el('div', '', 'dc-wb-toolbar');
    toolBar.setAttribute('role', 'toolbar');
    toolBar.setAttribute('aria-label', '白板互动工具');

    const toolDefs = [
      ['browse', '点选'],
      ['pen', '画笔'],
      ['highlighter', '荧光笔'],
      ['eraser', '橡皮'],
      ['note', '便签'],
      ['select', '框选提问']
    ];
    const toolButtons = new Map();
    const syncToolState = () => {
      for (const [id, btn] of toolButtons) {
        btn.setAttribute('aria-pressed', String(prevState.tool === id));
      }
      stage.dataset.wbTool = prevState.tool;
    };

    for (const [id, label] of toolDefs) {
      const btn = el('button', label, 'dc-button dc-wb-tool-btn');
      btn.type = 'button';
      btn.dataset.wbTool = id;
      btn.setAttribute('aria-pressed', String(prevState.tool === id));
      btn.onclick = () => {
        prevState.tool = id;
        syncToolState();
      };
      toolButtons.set(id, btn);
      toolBar.append(btn);
    }

    const colorWrap = el('div', '', 'dc-wb-colors');
    const colorBtns = [];
    for (const c of WB_COLORS) {
      const dot = el('button', '', 'dc-wb-color-dot');
      dot.type = 'button';
      dot.style.background = c.hex;
      dot.title = `颜色：${c.label}`;
      dot.setAttribute('aria-label', `颜色${c.label}`);
      dot.setAttribute('aria-pressed', String(prevState.color === c.hex));
      dot.onclick = () => {
        prevState.color = c.hex;
        for (const b of colorBtns) b.setAttribute('aria-pressed', String(b === dot));
      };
      colorBtns.push(dot);
      colorWrap.append(dot);
    }

    const clearBtn = el('button', '清空手绘', 'dc-button dc-wb-tool-btn dc-wb-danger');
    clearBtn.type = 'button';
    clearBtn.dataset.wbAction = 'clear';

    const askBoardBtn = el('button', '附带白板提问', 'dc-button dc-wb-tool-btn dc-wb-ask');
    askBoardBtn.type = 'button';
    askBoardBtn.dataset.wbAction = 'ask-board';

    toolBar.append(colorWrap, clearBtn, askBoardBtn);
    wrap.append(toolBar);

    const stage = el('div', '', 'dc-wb-canvas-wrap');
    stage.dataset.wbTool = prevState.tool;

    const svg = svgEl('svg', {viewBox: '0 0 800 500', class: 'dc-wb-svg', role: 'img', 'aria-label': wb.title || '互动推导白板画布'});
    const defs = svgEl('defs');
    const marker = svgEl('marker', {id: 'dc-wb-arrow-head', viewBox: '0 0 10 10', refX: '8', refY: '5', markerWidth: '6', markerHeight: '6', orient: 'auto-start-reverse'});
    marker.append(svgEl('path', {d: 'M0 0 10 5 0 10 Z', fill: '#3d61ce'}));
    defs.append(marker);
    svg.append(defs);

    const overlay = el('div', '', 'dc-wb-overlay');
    const shownSteps = steps.slice(0, maxCount);

    for (const step of shownSteps) {
      const color = step.color || '#1e3a8a';
      const xPct = Number.isFinite(step.x) ? step.x : 12;
      const yPct = Number.isFinite(step.y) ? step.y : 18;
      if (step.kind === 'axis') {
        svg.append(
          svgEl('line', {x1: 50, y1: 250, x2: 750, y2: 250, stroke: '#64748b', 'stroke-width': 2}),
          svgEl('line', {x1: 400, y1: 30, x2: 400, y2: 470, stroke: '#64748b', 'stroke-width': 2})
        );
      } else if (step.kind === 'arrow') {
        const x1 = xPct * 8, y1 = yPct * 5;
        const x2 = (Number.isFinite(step.toX) ? step.toX : 72) * 8;
        const y2 = (Number.isFinite(step.toY) ? step.toY : 48) * 5;
        svg.append(svgEl('line', {x1, y1, x2, y2, stroke: color, 'stroke-width': 2.5, 'marker-end': 'url(#dc-wb-arrow-head)'}));
        if (step.title || step.text) {
          const card = el('div', `${step.authorName ? `[${step.authorName}] ` : ''}${step.text || step.title}`, 'dc-wb-chip');
          card.style.left = `${((xPct + (step.toX ?? 72)) / 2)}%`;
          card.style.top = `${((yPct + (step.toY ?? 48)) / 2)}%`;
          overlay.append(card);
        }
      } else {
        const card = el(wb.lectureExcerpt ? 'button' : 'article', '', `dc-wb-node kind-${step.kind}`);
        if (wb.lectureExcerpt) {
          card.type = 'button';
          card.classList.add('dc-wb-excerpt');
          card.disabled = options.canAsk === false;
        }
        card.dataset.wbStepId = step.stepId || '';
        card.style.left = `${Math.min(76, Math.max(2, xPct))}%`;
        card.style.top = `${Math.min(78, Math.max(2, yPct))}%`;
        if (!wb.lectureExcerpt) card.style.borderColor = color;
        card.title = '点击向角色追问这一步推导';
        if (step.authorName) card.append(el('span', `${step.authorName}板书`, `dc-wb-author role-${step.authorRole || 'teacher'}`));
        if (step.title) card.append(el('strong', step.title, 'dc-wb-node-title'));
        if (step.text) {
          const bodyNode = el(wb.lectureExcerpt ? 'span' : 'div', '', 'dc-wb-node-body');
          if (step.kind === 'formula') renderLatexOrText(bodyNode, step.text);
          else bodyNode.textContent = step.text;
          card.append(bodyNode);
        }
        card.onclick = ev => {
          const keyboardExcerpt = wb.lectureExcerpt && ev.detail === 0;
          if (options.canAsk === false || (prevState.tool !== 'browse' && !keyboardExcerpt)) return;
          ev.stopPropagation();
          options.onAskStep?.(step);
        };
        overlay.append(card);
      }
    }

    const drawCanvas = document.createElement('canvas');
    drawCanvas.className = 'dc-wb-draw-canvas';
    drawCanvas.setAttribute('aria-label', '学生白板手绘层');

    const notesLayer = el('div', '', 'dc-wb-notes-layer');
    const selectBox = el('div', '', 'dc-wb-select-rect');
    selectBox.hidden = true;

    const syncAskButton = () => {
      askBoardBtn.disabled = options.canAsk === false || !(shownSteps.length ||
        annotations.strokes.length || annotations.notes.some(note => String(note.text || '').trim()));
    };
    const notifyChange = () => {
      syncAskButton();
      options.onAnnotationsChange?.({
        strokes: annotations.strokes.slice(-120),
        notes: annotations.notes.slice(-30)
      });
    };

    const redrawStrokes = () => {
      const rect = stage.getBoundingClientRect();
      const w = Math.max(260, Math.round(rect.width || 420));
      const h = Math.max(220, Math.round(rect.height || 300));
      const dpr = Math.min(2, window.devicePixelRatio || 1);
      if (drawCanvas.width !== Math.round(w * dpr) || drawCanvas.height !== Math.round(h * dpr)) {
        drawCanvas.width = Math.round(w * dpr);
        drawCanvas.height = Math.round(h * dpr);
      }
      const ctx = drawCanvas.getContext('2d');
      if (!ctx) return;
      ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
      ctx.clearRect(0, 0, w, h);
      ctx.lineCap = 'round';
      ctx.lineJoin = 'round';
      for (const stroke of annotations.strokes) {
        const pts = Array.isArray(stroke.points) ? stroke.points : [];
        if (pts.length < 2) continue;
        ctx.save();
        ctx.strokeStyle = stroke.color || '#2563eb';
        ctx.lineWidth = Number(stroke.width) || (stroke.tool === 'highlighter' ? 12 : 2.5);
        ctx.globalAlpha = stroke.tool === 'highlighter' ? 0.34 : 0.92;
        ctx.beginPath();
        ctx.moveTo((pts[0][0] / 100) * w, (pts[0][1] / 100) * h);
        for (let i = 1; i < pts.length; i++) {
          ctx.lineTo((pts[i][0] / 100) * w, (pts[i][1] / 100) * h);
        }
        ctx.stroke();
        ctx.restore();
      }
    };

    const renderNotes = () => {
      notesLayer.replaceChildren();
      for (const note of annotations.notes) {
        const card = el('div', '', 'dc-wb-sticky');
        card.dataset.noteId = note.id;
        card.style.left = `${Math.min(72, Math.max(2, note.x))}%`;
        card.style.top = `${Math.min(76, Math.max(2, note.y))}%`;
        card.style.background = note.color || '#fef9c3';

        const nHead = el('div', '', 'dc-wb-sticky-head');
        nHead.append(el('span', '便签', 'dc-wb-sticky-tag'));
        const del = el('button', '×', 'dc-wb-sticky-del');
        del.type = 'button';
        del.setAttribute('aria-label', '删除便签');
        del.onclick = ev => {
          ev.stopPropagation();
          annotations.notes = annotations.notes.filter(n => n.id !== note.id);
          renderNotes();
          notifyChange();
        };
        nHead.append(del);

        const ta = document.createElement('textarea');
        ta.className = 'dc-wb-sticky-input';
        ta.rows = 2;
        ta.maxLength = 120;
        ta.placeholder = '写下你的疑问或笔记…';
        ta.value = note.text || '';
        ta.oninput = () => {
          note.text = ta.value.slice(0, 120);
          notifyChange();
        };
        ta.onpointerdown = ev => ev.stopPropagation();

        card.append(nHead, ta);
        notesLayer.append(card);
      }
    };

    const pointToPct = ev => {
      const r = stage.getBoundingClientRect();
      return [
        clampPct(((ev.clientX - r.left) / Math.max(1, r.width)) * 100),
        clampPct(((ev.clientY - r.top) / Math.max(1, r.height)) * 100)
      ];
    };

    let activeStroke = null;
    let selectStart = null;

    stage.addEventListener('pointerdown', ev => {
      if (ev.target.closest('.dc-wb-sticky')) return;
      const tool = prevState.tool;
      if (tool === 'browse') return;
      const [x, y] = pointToPct(ev);
      if (tool === 'note') {
        if (annotations.notes.length >= 30) return;
        const id = `note-${Date.now().toString(36)}-${Math.random().toString(36).slice(2, 6)}`;
        annotations.notes.push({id, text: '', color: '#fef9c3', x: clampPct(x), y: clampPct(y)});
        renderNotes();
        notifyChange();
        const created = notesLayer.querySelector(`[data-note-id="${CSS.escape(id)}"] textarea`);
        created?.focus();
        return;
      }
      if (tool === 'eraser') {
        const before = annotations.strokes.length;
        annotations.strokes = annotations.strokes.filter(s =>
          !(s.points || []).some(([px, py]) => Math.hypot(px - x, py - y) < 6)
        );
        if (annotations.strokes.length !== before) {
          redrawStrokes();
          notifyChange();
        }
        return;
      }
      if (tool === 'select') {
        selectStart = {x, y};
        selectBox.hidden = false;
        selectBox.style.left = `${x}%`;
        selectBox.style.top = `${y}%`;
        selectBox.style.width = '0%';
        selectBox.style.height = '0%';
        stage.setPointerCapture?.(ev.pointerId);
        return;
      }
      if (tool === 'pen' || tool === 'highlighter') {
        activeStroke = {
          id: `st-${Date.now().toString(36)}-${Math.random().toString(36).slice(2, 6)}`,
          tool,
          color: prevState.color,
          width: tool === 'highlighter' ? 12 : 3,
          points: [[x, y]]
        };
        annotations.strokes.push(activeStroke);
        if (annotations.strokes.length > 120) annotations.strokes.shift();
        stage.setPointerCapture?.(ev.pointerId);
      }
    });

    stage.addEventListener('pointermove', ev => {
      if (activeStroke) {
        const [x, y] = pointToPct(ev);
        const last = activeStroke.points[activeStroke.points.length - 1];
        if (!last || Math.hypot(x - last[0], y - last[1]) >= 0.8) {
          if (activeStroke.points.length < 250) {
            activeStroke.points.push([x, y]);
            redrawStrokes();
          }
        }
      } else if (selectStart) {
        const [x, y] = pointToPct(ev);
        const left = Math.min(selectStart.x, x);
        const top = Math.min(selectStart.y, y);
        const width = Math.abs(x - selectStart.x);
        const height = Math.abs(y - selectStart.y);
        selectBox.style.left = `${left}%`;
        selectBox.style.top = `${top}%`;
        selectBox.style.width = `${width}%`;
        selectBox.style.height = `${height}%`;
      }
    });

    const finishPointer = ev => {
      if (activeStroke) {
        if (activeStroke.points.length === 1) {
          const [px, py] = activeStroke.points[0];
          activeStroke.points.push([clampPct(px + 0.4), clampPct(py + 0.4)]);
        }
        activeStroke = null;
        redrawStrokes();
        notifyChange();
      }
      if (selectStart) {
        const [x, y] = pointToPct(ev);
        const minX = Math.min(selectStart.x, x), maxX = Math.max(selectStart.x, x);
        const minY = Math.min(selectStart.y, y), maxY = Math.max(selectStart.y, y);
        selectStart = null;
        setTimeout(() => { selectBox.hidden = true; }, 450);
        if (options.canAsk !== false && (maxX - minX >= 3 || maxY - minY >= 3)) {
          const hitSteps = shownSteps.filter(s => {
            const excerpt = overlay.querySelector('.dc-wb-excerpt');
            if (excerpt) {
              const bounds = stage.getBoundingClientRect();
              const card = excerpt.getBoundingClientRect();
              return card.left <= bounds.left + maxX * bounds.width / 100 &&
                card.right >= bounds.left + minX * bounds.width / 100 &&
                card.top <= bounds.top + maxY * bounds.height / 100 &&
                card.bottom >= bounds.top + minY * bounds.height / 100;
            }
            const sx = Number.isFinite(s.x) ? s.x : 12;
            const sy = Number.isFinite(s.y) ? s.y : 18;
            return sx >= minX - 10 && sx <= maxX + 10 && sy >= minY - 10 && sy <= maxY + 10;
          });
          const hitNotes = annotations.notes.filter(n =>
            n.x >= minX - 10 && n.x <= maxX + 10 && n.y >= minY - 10 && n.y <= maxY + 10 && String(n.text || '').trim()
          );
          const hitStrokes = annotations.strokes.filter(s =>
            (s.points || []).some(([px, py]) => px >= minX && px <= maxX && py >= minY && py <= maxY)
          );
          const summaryParts = [];
          if (hitSteps.length) summaryParts.push(`${wb.lectureExcerpt ? '讲义摘录' : '板书步骤'}：${hitSteps.map(s => `${s.title ? s.title + '：' : ''}${s.text || s.kind}`).join('；')}`);
          if (hitNotes.length) summaryParts.push(`学生便签：${hitNotes.map(n => n.text.trim()).join('；')}`);
          if (hitStrokes.length) summaryParts.push(`含 ${hitStrokes.length} 处手绘圈画`);
          if (!summaryParts.length) {
            selectionStatus.textContent = '选区内没有可附带的内容。';
            return;
          }
          selectionStatus.textContent = '';
          const label = hitSteps.length
            ? `白板框选（${hitSteps[0].title || '推导步骤'}等 ${hitSteps.length} 项）`
            : hitNotes.length
              ? `白板便签（${hitNotes[0].text.slice(0, 12)}）`
              : `白板区域（${Math.round(minX)}%,${Math.round(minY)}% ~ ${Math.round(maxX)}%,${Math.round(maxY)}%）`;
          options.onSelectRegion?.({
            label,
            summary: summaryParts.join(' | '),
            region: {minX, minY, maxX, maxY},
            stepIds: hitSteps.map(s => s.stepId).filter(Boolean),
            notes: hitNotes.map(n => n.text.trim())
          });
        }
      }
    };
    stage.addEventListener('pointerup', finishPointer);
    stage.addEventListener('pointercancel', finishPointer);

    clearBtn.onclick = () => {
      annotations.strokes = [];
      annotations.notes = [];
      redrawStrokes();
      renderNotes();
      notifyChange();
    };

    askBoardBtn.onclick = () => {
      const noteTexts = annotations.notes.map(n => String(n.text || '').trim()).filter(Boolean);
      const stepTexts = shownSteps.slice(-4).map(s => `${s.title ? s.title + '：' : ''}${s.text || s.kind}`);
      const parts = [];
      if (stepTexts.length) parts.push(`${wb.lectureExcerpt ? '讲义摘录' : '当前白板板书'}：${stepTexts.join('；')}`);
      if (noteTexts.length) parts.push(`学生便签：${noteTexts.join('；')}`);
      if (annotations.strokes.length) parts.push(`学生手绘标注共 ${annotations.strokes.length} 笔`);
      if (!parts.length) return;
      options.onSelectRegion?.({
        label: wb.lectureExcerpt ? '当前白板 · 讲义摘录' :
          `当前白板（${shownSteps.length}步/${annotations.strokes.length}笔/${noteTexts.length}便签）`,
        summary: parts.join(' | '),
        stepIds: shownSteps.map(s => s.stepId).filter(Boolean),
        notes: noteTexts
      });
    };
    const selectionStatus = el('p', '', 'dc-wb-selection-status');
    selectionStatus.setAttribute('role', 'status');
    wrap.append(selectionStatus);
    syncAskButton();

    stage.append(svg, overlay, drawCanvas, notesLayer, selectBox);
    if (!steps.length && !annotations.strokes.length && !annotations.notes.length) {
      stage.append(el('p', 'AI 角色板书推导会实时呈现在这里；你也可以点击上方「画笔 / 便签 / 框选提问」直接在白板上涂画并与角色互动。', 'dc-wb-empty-overlay'));
    }
    wrap.append(stage);

    if (shownSteps.length && !wb.lectureExcerpt) {
      const list = el('ol', '', 'dc-wb-step-list');
      for (const [idx, step] of shownSteps.entries()) {
        const prefix = step.authorName ? `【${step.authorName}】` : '';
        const li = el('li', `${prefix}${step.title ? step.title + '：' : ''}${step.text || step.kind}`, idx === shownSteps.length - 1 ? 'is-latest' : '');
        li.dataset.wbStepId = step.stepId || '';
        li.title = '点击高亮该板书步骤并可向角色追问';
        li.onclick = () => {
          highlightWhiteboardStep(wrap, step.stepId);
          options.onAskStep?.(step);
        };
        list.append(li);
      }
      wrap.append(list);
    }

    container.append(wrap);
    renderNotes();
    requestAnimationFrame(redrawStrokes);
    if (typeof ResizeObserver === 'function') {
      if (container.__wbObserver) container.__wbObserver.disconnect();
      container.__wbObserver = new ResizeObserver(() => redrawStrokes());
      container.__wbObserver.observe(stage);
    }
    return wrap;
  }

  function renderPblBoard(container, pbl, handlers = {}) {
    container.replaceChildren();
    if (!pbl || !Array.isArray(pbl.milestones)) {
      const empty = el('div', '', 'dc-empty');
      empty.append(el('h2', '暂未配置项目任务（PBL）'), el('p', '当课程安排项目制探索任务时，这里的阶段里程碑与成果提交卡片会自动启用。'));
      container.append(empty);
      return;
    }
    const board = el('section', '', 'dc-pbl-board');
    board.id = 'dc-pbl-board';
    const doneCount = pbl.milestones.filter(m => m.status === 'done').length;
    const head = el('div', '', 'dc-pbl-head');
    head.append(
      el('h2', pbl.title || '项目任务看板'),
      el('span', `角色：${pbl.roleName || '项目探索者'} · 进度 ${doneCount}/${pbl.milestones.length}`, 'dc-pbl-meta')
    );
    board.append(head);
    board.append(el('p', pbl.scenario || '', 'dc-pbl-scenario'));

    const grid = el('div', '', 'dc-pbl-grid');
    for (const m of pbl.milestones) {
      const card = el('article', '', `dc-pbl-card status-${m.status}`);
      card.dataset.milestoneId = m.id;
      const cHead = el('div', '', 'dc-pbl-card-head');
      cHead.append(el('h3', m.title));
      const statusSel = document.createElement('select');
      statusSel.setAttribute('aria-label', `${m.title} 状态`);
      for (const [val, label] of [['todo', '待开始'], ['in_progress', '进行中'], ['done', '已完成']]) {
        const opt = el('option', label);
        opt.value = val;
        if (m.status === val) opt.selected = true;
        statusSel.append(opt);
      }
      cHead.append(statusSel);
      card.append(cHead, el('p', m.goal, 'dc-pbl-goal'));
      if (m.deliverableHint) card.append(el('p', `建议产出：${m.deliverableHint}`, 'dc-pbl-hint'));

      const subArea = document.createElement('textarea');
      subArea.rows = 2;
      subArea.className = 'dc-pbl-submission';
      subArea.placeholder = '记录阶段成果、实验观察或思路说明…';
      subArea.value = m.submission || '';

      const saveBtn = el('button', '保存里程碑进度', 'dc-button');
      saveBtn.type = 'button';
      saveBtn.onclick = async () => {
        saveBtn.disabled = true;
        saveBtn.textContent = '保存中…';
        try {
          await handlers.onSaveMilestone?.(m.id, statusSel.value, subArea.value);
          saveBtn.textContent = '已保存';
        } catch (err) {
          saveBtn.textContent = err?.message || '保存失败';
        } finally {
          setTimeout(() => { saveBtn.disabled = false; saveBtn.textContent = '保存里程碑进度'; }, 1200);
        }
      };
      card.append(subArea, saveBtn);
      grid.append(card);
    }
    board.append(grid);
    container.append(board);
    return board;
  }

  function inferActionLabel(turn) {
    if (turn.actionLabel) return turn.actionLabel;
    const acts = Array.isArray(turn.stageActions) ? turn.stageActions : [];
    for (const a of acts) {
      if (a.type === 'whiteboard_step') return '板书要点';
      if (a.type === 'spotlight' || a.type === 'laser_point') return '指向重点';
      if (a.type === 'set_lab_state') return '操作实验';
    }
    if (turn.callOnStudent) return '核心追问';
    if (turn.role === 'peer') return /[？?]/.test(turn.text || '') ? '提出疑惑' : '生活比喻';
    if (turn.role === 'assistant') return '避坑提醒';
    if (turn.role === 'teacher') return '核心讲解';
    return '';
  }

  function extractFocusQuestion(rawText) {
    const clean = String(rawText || '').replace(/\s+/g, ' ').trim();
    if (!clean) return '';
    const parts = clean.split(/(?<=[。！？!?;；])/).map(s => s.trim()).filter(Boolean);
    let qIdx = -1;
    for (let i = parts.length - 1; i >= 0; i--) {
      if (/[？?]/.test(parts[i])) { qIdx = i; break; }
    }
    let chosen = '';
    if (qIdx >= 0) {
      chosen = parts[qIdx];
      if (qIdx > 0 && chosen.length <= 24 && parts[qIdx - 1].length + chosen.length <= 105) {
        chosen = `${parts[qIdx - 1]} ${chosen}`;
      }
    } else {
      chosen = parts.at(-1) || clean;
    }
    return chosen.length > 110 ? `${chosen.slice(0, 108)}…` : chosen;
  }

  function buildZeroCostOpeningDialogue(castInput, lessonTitle = '', sectionTitle = '') {
    const cast = resolveCast(castInput);
    const teacher = cast.find(c => c.role === 'teacher') || cast[0];
    const peer = cast.find(c => c.role === 'peer') || cast[1] || cast[0];
    const assistant = cast.find(c => c.role === 'assistant') || cast[2] || cast[0];
    const topic = sectionTitle || lessonTitle || '本节重点';
    return [
      {
        speakerId: teacher.id || 'teacher',
        speakerName: teacher.name || '主讲老师',
        role: 'teacher',
        avatarVariant: teacher.avatarVariant ?? 0,
        actionLabel: '课堂导读',
        text: `欢迎进入《${lessonTitle || '本节课堂'}》！这一节我们先聚焦「${topic}」，先看看中间讲义的核心主线。`,
        callOnStudent: false
      },
      {
        speakerId: peer.id || 'peer',
        speakerName: peer.name || '同桌',
        role: 'peer',
        avatarVariant: peer.avatarVariant ?? 1,
        actionLabel: '好奇提问',
        text: `刚看到「${topic}」这一段我就有点好奇——有哪些最容易混淆的细节？要不我们一起先讨论一下？`,
        callOnStudent: false
      },
      {
        speakerId: assistant.id || 'assistant',
        speakerName: assistant.name || '助教',
        role: 'assistant',
        avatarVariant: assistant.avatarVariant ?? 2,
        actionLabel: '白板就绪',
        text: `左侧互动白板已经打开啦！你可以直接手绘、贴便签或框选重点问我们，也可以点下方「让角色围绕本节讨论」看我们边聊边板书。`,
        callOnStudent: false
      }
    ];
  }

  function renderDialogueTurns(turns, handlers = {}) {
    if (!Array.isArray(turns) || !turns.length) return null;
    const strip = el('div', '', 'dc-dialogue-turns');
    strip.setAttribute('aria-label', '多角色课堂你来我往对话');
    const castMap = new Map(resolveCast(handlers.cast).map(c => [c.id, c]));
    const castNameMap = new Map(resolveCast(handlers.cast).map(c => [c.name, c]));

    const barHead = el('div', '', 'dc-dialogue-strip-bar');
    barHead.append(el('span', handlers.metaLabel || `协同课堂 · ${turns.length} 次角色接力`, 'dc-dialogue-strip-meta'));
    if (handlers.onReplay) {
      const replayBtn = el('button', '重播', 'dc-button dc-dialogue-replay');
      replayBtn.type = 'button';
      replayBtn.onclick = () => handlers.onReplay(turns, strip);
      barHead.append(replayBtn);
    }
    strip.append(barHead);

    const typingIndicator = el('div', '', 'dc-dialogue-typing');
    typingIndicator.hidden = true;
    strip.append(typingIndicator);

    for (const [idx, turn] of turns.entries()) {
      const role = turn.role || 'teacher';
      const castMember = castMap.get(turn.speakerId) || castNameMap.get(turn.speakerName);
      const variant = Number.isInteger(turn.avatarVariant) ? turn.avatarVariant : (castMember?.avatarVariant ?? (idx % 4));
      const card = el('article', '', `dc-dialogue-card role-${role}${turn.callOnStudent ? ' is-call-on' : ''}${handlers.hideInitial && idx > 0 ? ' is-pending-reveal' : ' is-revealed'}`);
      card.dataset.turnIndex = String(idx);
      card.dataset.speakerId = turn.speakerId || '';
      card.dataset.speakerName = turn.speakerName || ROLE_LABELS[role] || '角色';
      card.dataset.speakerRole = role;
      if (handlers.hideInitial && idx > 0) card.hidden = true;

      const avatarCol = el('div', '', 'dc-dialogue-avatar');
      avatarCol.append(createAvatarSvgNode(role, variant));

      const contentCol = el('div', '', 'dc-dialogue-main');
      const header = el('div', '', 'dc-dialogue-head');
      header.append(
        el('strong', turn.speakerName || castMember?.name || ROLE_LABELS[role] || '课堂角色', 'dc-dialogue-name'),
        el('span', ROLE_LABELS[role] || '角色', `dc-dialogue-badge role-${role}`)
      );
      const actLabel = inferActionLabel(turn);
      if (actLabel) header.append(el('span', actLabel, 'dc-dialogue-action-tag'));
      if (turn.callOnStudent) header.append(el('span', '点名问你', 'dc-call-on-tag'));
      contentCol.append(header);

      const rawTurnText = String(turn.text || '').trim();
      const body = handlers.rich ? handlers.rich(rawTurnText) : el('p', rawTurnText, 'dc-dialogue-text');
      const needsClamp = !turn.callOnStudent && rawTurnText.length > 110;
      if (needsClamp) {
        const wrap = el('div', '', 'dc-dialogue-body-wrap is-clamped');
        wrap.append(body);
        contentCol.append(wrap);
        const expandBtn = el('button', '展开全文', 'dc-dialogue-expand-btn');
        expandBtn.type = 'button';
        expandBtn.setAttribute('aria-expanded', 'false');
        expandBtn.onclick = ev => {
          ev.stopPropagation();
          const clamped = wrap.classList.toggle('is-clamped');
          expandBtn.textContent = clamped ? '展开全文' : '收起';
          expandBtn.setAttribute('aria-expanded', String(!clamped));
        };
        contentCol.append(expandBtn);
      } else {
        contentCol.append(body);
      }

      const footActions = el('div', '', 'dc-dialogue-foot');
      if (turn.callOnStudent && handlers.onInterject) {
        const replyBtn = el('button', `回应 ${turn.speakerName || 'TA'}`, 'dc-button dc-dialogue-reply');
        replyBtn.type = 'button';
        replyBtn.onclick = ev => { ev.stopPropagation(); handlers.onInterject(turn); };
        footActions.append(replyBtn);
      }
      if (Array.isArray(turn.stageActions) && turn.stageActions.length && handlers.onFocusTurn) {
        const syncBtn = el('button', '联动白板/讲义', 'dc-button dc-dialogue-sync');
        syncBtn.type = 'button';
        syncBtn.onclick = ev => { ev.stopPropagation(); handlers.onFocusTurn(turn); };
        footActions.append(syncBtn);
      }
      if (footActions.childElementCount) contentCol.append(footActions);

      card.append(avatarCol, contentCol);
      strip.append(card);
    }
    return strip;
  }

  function renderStreamingDialogueTurns(container, streamRecords, castInput, hooks = {}) {
    if (!container) return false;
    const turnRecords = (Array.isArray(streamRecords) ? streamRecords : [])
      .filter(r => r && r.field === 'dialogue_turn' && r.state !== 'revised')
      .sort((a, b) => (a.actionIndex ?? 0) - (b.actionIndex ?? 0));

    if (!turnRecords.length) {
      if (container.__streamCards) container.__streamCards.clear();
      container.replaceChildren();
      container.hidden = true;
      return false;
    }

    container.hidden = false;
    if (!container.__streamCards) container.__streamCards = new Map();
    const cast = resolveCast(castInput);
    const castByName = new Map(cast.map(c => [c.name, c]));
    const castByRole = new Map(cast.map(c => [c.role, c]));
    const usedKeys = new Set();

    let activeStreamingRec = null;
    for (const rec of turnRecords) {
      const idx = Number.isInteger(rec.actionIndex) ? rec.actionIndex : 0;
      const key = rec.key || `turn:${idx}`;
      usedKeys.add(key);
      const role = rec.speakerRole || (idx === 0 ? 'teacher' : idx === 1 ? 'peer' : 'assistant');
      const member = castByName.get(rec.speakerName) || castByRole.get(role) || cast[idx % cast.length];
      const speakerName = rec.speakerName || member?.name || ROLE_LABELS[role] || '课堂角色';
      const actionLabel = rec.actionLabel || (rec.state === 'streaming' ? '正在发言' : '');
      const variant = member?.avatarVariant ?? (idx % 4);

      let entry = container.__streamCards.get(key);
      if (!entry) {
        const card = el('article', '', `dc-dialogue-card role-${role} is-revealed is-streaming-card`);
        card.dataset.streamTurnKey = key;
        const avatarCol = el('div', '', 'dc-dialogue-avatar');
        avatarCol.append(createAvatarSvgNode(role, variant));
        const contentCol = el('div', '', 'dc-dialogue-main');
        const header = el('div', '', 'dc-dialogue-head');
        const nameEl = el('strong', speakerName, 'dc-dialogue-name');
        const roleEl = el('span', ROLE_LABELS[role] || '角色', `dc-dialogue-badge role-${role}`);
        const actEl = el('span', actionLabel, 'dc-dialogue-action-tag');
        actEl.hidden = !actionLabel;
        const liveDot = el('span', '流式生成中', 'dc-stream-live-pill');
        header.append(nameEl, roleEl, actEl, liveDot);
        const textNode = el('div', '', 'dc-dialogue-text gy-stream-text');
        contentCol.append(header, textNode);
        card.append(avatarCol, contentCol);
        entry = {card, nameEl, roleEl, actEl, liveDot, textNode, text: '', role};
        container.__streamCards.set(key, entry);
      }

      if (entry.nameEl.textContent !== speakerName) entry.nameEl.textContent = speakerName;
      if (entry.actEl.textContent !== actionLabel) {
        entry.actEl.textContent = actionLabel;
        entry.actEl.hidden = !actionLabel;
      }
      entry.liveDot.hidden = rec.state !== 'streaming';
      entry.card.classList.toggle('is-active-turn', rec.state === 'streaming');

      const nextText = String(rec.text || '');
      if (entry.text !== nextText) {
        if (entry.textNode.childNodes.length === 1 && entry.textNode.firstChild.nodeType === 3 && nextText.startsWith(entry.text)) {
          entry.textNode.firstChild.appendData(nextText.slice(entry.text.length));
        } else {
          entry.textNode.textContent = nextText;
        }
        entry.text = nextText;
      }
      if (rec.revisions?.length && hooks.streamNotice) {
        hooks.streamNotice(entry.card, rec);
      }
      if (rec.state === 'streaming') activeStreamingRec = {speakerName, role, actionLabel};
    }

    for (const [key, entry] of container.__streamCards.entries()) {
      if (!usedKeys.has(key)) {
        entry.card.remove();
        container.__streamCards.delete(key);
      }
    }
    let cursor = container.firstChild;
    for (const rec of turnRecords) {
      const idx = Number.isInteger(rec.actionIndex) ? rec.actionIndex : 0;
      const entry = container.__streamCards.get(rec.key || `turn:${idx}`);
      if (!entry) continue;
      if (entry.card === cursor) cursor = cursor.nextSibling;
      else container.insertBefore(entry.card, cursor);
    }

    if (activeStreamingRec && hooks.castHost) {
      setStageSpeakerState(hooks.castHost, {speakerName: activeStreamingRec.speakerName, role: activeStreamingRec.role},
        activeStreamingRec.actionLabel || '正在发言', {speaking: true});
    }
    return true;
  }

  let activeSequence = null;

  function skipDialogueSequence() {
    if (!activeSequence) return;
    activeSequence.skip();
  }

  function pauseDialogueSequence() {
    if (!activeSequence) return false;
    return activeSequence.pause();
  }

  function resumeDialogueSequence() {
    if (!activeSequence) return false;
    return activeSequence.resume();
  }

  function isDialoguePaused() {
    return Boolean(activeSequence?.isPaused());
  }

  function playDialogueSequence(turnKey, turns, strip, hooks = {}) {
    if (!Array.isArray(turns) || !turns.length) return;
    if (activeSequence && activeSequence.turnKey === turnKey && !hooks.forceReplay) return;
    if (activeSequence) activeSequence.abort();

    let cancelled = false, skipped = false, paused = false, timer = 0, nextIdx = 0;
    const cards = strip ? [...strip.querySelectorAll('.dc-dialogue-card')] : [];
    const typingBar = strip ? strip.querySelector('.dc-dialogue-typing') : null;
    const castHost = hooks.castHost;
    hooks.onSequenceState?.(true, false);

    const setTypingHint = turn => {
      if (!typingBar) return;
      if (!turn) { typingBar.hidden = true; typingBar.textContent = ''; return; }
      const act = inferActionLabel(turn) || '正在发言';
      typingBar.textContent = `${turn.speakerName || ROLE_LABELS[turn.role] || '角色'} ${act}…`;
      typingBar.hidden = false;
    };

    const finishAll = (executeRemainingActions) => {
      clearTimeout(timer);
      setTypingHint(null);
      if (root.speechSynthesis && ttsEnabled) {
        try { root.speechSynthesis.cancel(); } catch (_) {}
      }
      if (executeRemainingActions) {
        for (const [idx, turn] of turns.entries()) {
          if (cards[idx]) {
            cards[idx].hidden = false;
            cards[idx].classList.remove('is-pending-reveal', 'is-active-turn');
            cards[idx].classList.add('is-revealed');
          }
          if (Array.isArray(turn.stageActions) && turn.stageActions.length) {
            playActions(`${turnKey}:turn:${idx}`, turn.stageActions, hooks);
          }
        }
      }
      const last = turns[turns.length - 1];
      if (last?.callOnStudent) {
        setStageSpeakerState(castHost, last, '等待你回答', {speaking: false, callOnStudent: true});
      } else {
        setStageSpeakerState(castHost, {}, '聆听中', {speaking: false});
      }
      if (activeSequence?.controller === ctrl) activeSequence = null;
      hooks.onSequenceState?.(false, false);
    };

    const runStep = (idx) => {
      if (cancelled || skipped) return;
      nextIdx = idx;
      if (paused) return;
      if (idx >= turns.length) {
        finishAll(false);
        return;
      }
      const turn = turns[idx];
      const card = cards[idx];
      for (const c of cards) c.classList.remove('is-active-turn');
      if (card) {
        card.hidden = false;
        card.classList.remove('is-pending-reveal');
        card.classList.add('is-revealed', 'is-active-turn');
        card.scrollIntoView?.({block: 'nearest', behavior: 'smooth'});
      }
      const label = inferActionLabel(turn) || (ttsEnabled ? '正在朗读' : '正在发言');
      setStageSpeakerState(castHost, {speakerId: turn.speakerId, speakerName: turn.speakerName, role: turn.role}, label, {
        speaking: true, callOnStudent: Boolean(turn.callOnStudent)
      });
      if (Array.isArray(turn.stageActions) && turn.stageActions.length) {
        playActions(`${turnKey}:turn:${idx}`, turn.stageActions, hooks);
      }
      nextIdx = idx + 1;
      if (idx + 1 >= turns.length) {
        setTypingHint(null);
        timer = setTimeout(() => { if (!cancelled && !paused) finishAll(false); }, ttsEnabled ? 2200 : 700);
        if (ttsEnabled) speak(turn.text, turn.role, () => { if (!cancelled && !paused) finishAll(false); });
        return;
      }
      setTypingHint(turns[idx + 1]);
      if (ttsEnabled) {
        speak(turn.text, turn.role, () => { if (!cancelled && !paused) runStep(idx + 1); });
      } else {
        const reduced = root.matchMedia?.('(prefers-reduced-motion: reduce)').matches;
        timer = setTimeout(() => { if (!cancelled && !paused) runStep(idx + 1); }, reduced ? 120 : 950);
      }
    };

    const ctrl = {
      turnKey,
      abort() { cancelled = true; clearTimeout(timer); setTypingHint(null); hooks.onSequenceState?.(false, false); },
      skip() { skipped = true; cancelled = true; finishAll(true); },
      pause() {
        if (paused || cancelled) return false;
        paused = true;
        clearTimeout(timer);
        if (root.speechSynthesis && ttsEnabled) { try { root.speechSynthesis.cancel(); } catch (_) {} }
        if (typingBar) { typingBar.textContent = '已暂停播报，点击「继续」恢复'; typingBar.hidden = false; }
        hooks.onSequenceState?.(true, true);
        return true;
      },
      resume() {
        if (!paused || cancelled) return false;
        paused = false;
        hooks.onSequenceState?.(true, false);
        runStep(nextIdx);
        return true;
      },
      isPaused() { return paused; }
    };
    activeSequence = {
      turnKey,
      controller: ctrl,
      skip: () => ctrl.skip(),
      abort: () => ctrl.abort(),
      pause: () => ctrl.pause(),
      resume: () => ctrl.resume(),
      isPaused: () => ctrl.isPaused()
    };

    if (hooks.forceReplay) {
      for (const c of cards) {
        c.hidden = true;
        c.classList.remove('is-revealed', 'is-active-turn');
        c.classList.add('is-pending-reveal');
      }
    }

    runStep(0);
  }

  function showLaserPointer(readingNode, xPct, yPct, label, authorName = '') {
    if (!readingNode) return;
    let dot = readingNode.querySelector('.dc-laser-pointer');
    if (!dot) {
      dot = el('div', '', 'dc-laser-pointer');
      dot.setAttribute('aria-hidden', 'true');
      readingNode.append(dot);
    }
    const text = `${authorName ? `${authorName}：` : ''}${label || '重点注意'}`;
    dot.replaceChildren(el('span', '', 'dc-laser-dot'), el('span', text, 'dc-laser-label'));
    const x = Math.min(92, Math.max(6, Number(xPct) || 50));
    const y = Math.min(90, Math.max(8, Number(yPct) || 50));
    dot.style.left = `${x}%`;
    dot.style.top = `${readingNode.scrollTop + readingNode.clientHeight * (y / 100)}px`;
    dot.hidden = false;
    clearTimeout(laserTimer);
    laserTimer = setTimeout(() => { if (dot) dot.hidden = true; }, 3400);
  }

  const playedTurnKeys = new Set();

  function playActions(turnKey, actions, hooks = {}) {
    if (!Array.isArray(actions) || !actions.length) return;
    if (turnKey) {
      if (playedTurnKeys.has(turnKey)) return;
      playedTurnKeys.add(turnKey);
      if (playedTurnKeys.size > 200) {
        const first = playedTurnKeys.values().next().value;
        playedTurnKeys.delete(first);
      }
    }
    for (const action of actions) {
      if (!action || typeof action !== 'object') continue;
      const author = action.authorName || '';
      if (action.type === 'switch_view' && action.view) {
        hooks.switchView?.(action.view);
      } else if (action.type === 'focus_block' || action.type === 'spotlight') {
        const target = hooks.findBlock?.(action.targetId);
        if (target) {
          target.classList.add('dc-stage-spotlight');
          target.scrollIntoView({block: 'center', behavior: 'smooth'});
          if (action.caption || action.excerpt || author) {
            let note = target.querySelector('.dc-spotlight-note');
            if (!note) {
              note = el('p', '', 'dc-spotlight-note');
              target.prepend(note);
            }
            const prefix = author ? `【${author} 指向重点】` : '';
            note.textContent = `${prefix}${action.caption ? action.caption + ' ' : ''}${action.excerpt ? `「${action.excerpt}」` : ''}`.trim();
          }
          setTimeout(() => target.classList.remove('dc-stage-spotlight'), 4200);
        }
      } else if (action.type === 'laser_point') {
        const target = action.targetId ? hooks.findBlock?.(action.targetId) : null;
        if (target) target.scrollIntoView({block: 'center', behavior: 'smooth'});
        showLaserPointer(hooks.readingNode, action.x, action.y, action.label, author);
      } else if (action.type === 'set_lab_state' && action.mediaId && action.patch) {
        document.dispatchEvent(new CustomEvent('gangyi:lab-demo-state', {
          detail: {mediaId: action.mediaId, patch: action.patch, caption: action.caption || '', authorName: author}
        }));
      } else if (action.type === 'whiteboard_step') {
        whiteboardVisibleLimit = Infinity;
        hooks.onWhiteboardStep?.(action);
      } else if (action.type === 'speak') {
        speak(action.text, action.role || 'teacher');
      }
    }
  }

  root.GangyiClassroomStage = Object.freeze({
    pickRandomCast,
    resolveCast,
    renderStageCastBar,
    setStageSpeakerState,
    createAvatarSvgNode,
    isTtsEnabled,
    setTtsEnabled,
    speak,
    renderWhiteboardPanel,
    highlightWhiteboardStep,
    renderPblBoard,
    buildZeroCostOpeningDialogue,
    extractFocusQuestion,
    renderDialogueTurns,
    renderStreamingDialogueTurns,
    playDialogueSequence,
    pauseDialogueSequence,
    resumeDialogueSequence,
    isDialoguePaused,
    skipDialogueSequence,
    playActions
  });
})(typeof globalThis === 'object' ? globalThis : this);
