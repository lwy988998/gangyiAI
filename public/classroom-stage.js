/* 深度课堂舞台导演、校园三人组角色舞台栏、SVG 头像、独立角色气泡流、逐条演出、共享白板与静音可控原生语音。 */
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
      if (badge) badge.textContent = matched ? stateLabel : '聆听中';
    }
  }

  function renderStageCastBar(host, castInput, options = {}) {
    if (!host) return;
    const cast = resolveCast(castInput);
    const origin = options.castOrigin === 'ai' ? 'AI 已按学习偏好定制阵容' : '随机校园三人组（首次对话后 AI 将随偏好细化）';
    host.hidden = false;
    host.replaceChildren();

    const header = el('div', '', 'dc-stage-cast-head');
    const titleWrap = el('div', '', 'dc-stage-cast-titlewrap');
    titleWrap.append(
      el('strong', '协同课堂舞台', 'dc-stage-cast-title'),
      el('span', origin, 'dc-stage-cast-origin')
    );
    const ops = el('div', '', 'dc-stage-cast-ops');
    const shuffleBtn = el('button', '换一批角色', 'dc-button dc-cast-shuffle');
    shuffleBtn.id = 'dc-cast-shuffle-btn';
    shuffleBtn.type = 'button';
    shuffleBtn.disabled = Boolean(options.busy);
    shuffleBtn.onclick = () => options.onShuffleCast?.();

    const skipBtn = el('button', '一键全部显示', 'dc-button dc-cast-skip');
    skipBtn.id = 'dc-cast-skip-btn';
    skipBtn.type = 'button';
    skipBtn.hidden = !options.sequencePlaying;
    skipBtn.onclick = () => options.onSkipSequence?.();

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
      card.dataset.speakerId = member.id || role;
      card.dataset.speakerName = member.name || ROLE_LABELS[role] || '角色';
      card.dataset.speakerRole = role;
      card.setAttribute('aria-label', `向${member.name || ROLE_LABELS[role]}提问：${member.persona || ''}`);

      const avatarWrap = el('div', '', 'dc-cast-avatar');
      avatarWrap.append(createAvatarSvgNode(role, member.avatarVariant || 0));

      const info = el('div', '', 'dc-cast-info');
      const nameRow = el('div', '', 'dc-cast-namerow');
      nameRow.append(
        el('strong', member.name || ROLE_LABELS[role], 'dc-cast-name'),
        el('span', `${ROLE_LABELS[role] || '角色'}${member.styleTag ? ' · ' + member.styleTag : ''}`, 'dc-cast-rolebadge')
      );
      const persona = el('p', member.persona || '', 'dc-cast-persona');
      const statusRow = el('div', '', 'dc-cast-statusrow');
      const statusBadge = el('span', '聆听中', 'dc-cast-status');
      const talkHint = el('span', '点击找 TA 聊', 'dc-cast-talkhint');
      statusRow.append(statusBadge, talkHint);

      info.append(nameRow, persona, statusRow);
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

  function renderWhiteboardPanel(container, whiteboard, options = {}) {
    container.replaceChildren();
    const wrap = el('section', '', 'dc-whiteboard-panel');
    wrap.id = 'dc-whiteboard-panel';
    const wb = whiteboard && typeof whiteboard === 'object' ? whiteboard : {title: '共享推导白板', steps: []};
    const steps = Array.isArray(wb.steps) ? wb.steps : [];

    const head = el('div', '', 'dc-wb-head');
    head.append(el('h2', wb.title || '共享推导白板'));
    const controls = el('div', '', 'dc-wb-controls');
    const maxCount = Math.min(whiteboardVisibleLimit, steps.length);

    const prevBtn = el('button', '上一步', 'dc-button');
    prevBtn.type = 'button';
    prevBtn.disabled = maxCount <= 1;
    prevBtn.onclick = () => {
      whiteboardVisibleLimit = Math.max(1, maxCount - 1);
      renderWhiteboardPanel(container, wb, options);
    };
    const nextBtn = el('button', '下一步', 'dc-button');
    nextBtn.type = 'button';
    nextBtn.disabled = maxCount >= steps.length;
    nextBtn.onclick = () => {
      whiteboardVisibleLimit = Math.min(steps.length, maxCount + 1);
      renderWhiteboardPanel(container, wb, options);
    };
    const allBtn = el('button', '全部展示', 'dc-button');
    allBtn.type = 'button';
    allBtn.disabled = maxCount >= steps.length;
    allBtn.onclick = () => {
      whiteboardVisibleLimit = Infinity;
      renderWhiteboardPanel(container, wb, options);
    };
    const stepInfo = el('span', steps.length ? `${maxCount} / ${steps.length} 步` : '等待老师板书', 'dc-wb-counter');
    controls.append(stepInfo, prevBtn, nextBtn, allBtn);
    head.append(controls);
    wrap.append(head);

    if (!steps.length) {
      wrap.append(el('p', '当 AI 老师推演公式、画图拆解思路或通过舞台导演指令板书时，每一步会实时呈现在这里。', 'dc-wb-empty'));
      container.append(wrap);
      return wrap;
    }

    const stage = el('div', '', 'dc-wb-canvas-wrap');
    const svg = svgEl('svg', {viewBox: '0 0 800 460', class: 'dc-wb-svg', role: 'img', 'aria-label': wb.title || '共享推导白板画布'});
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
          svgEl('line', {x1: 60, y1: 230, x2: 740, y2: 230, stroke: '#64748b', 'stroke-width': 2}),
          svgEl('line', {x1: 400, y1: 30, x2: 400, y2: 430, stroke: '#64748b', 'stroke-width': 2})
        );
      } else if (step.kind === 'arrow') {
        const x1 = xPct * 8, y1 = yPct * 4.6;
        const x2 = (Number.isFinite(step.toX) ? step.toX : 72) * 8;
        const y2 = (Number.isFinite(step.toY) ? step.toY : 48) * 4.6;
        svg.append(svgEl('line', {x1, y1, x2, y2, stroke: color, 'stroke-width': 2.5, 'marker-end': 'url(#dc-wb-arrow-head)'}));
        if (step.title || step.text) {
          const card = el('div', `${step.authorName ? `[${step.authorName}] ` : ''}${step.text || step.title}`, 'dc-wb-chip');
          card.style.left = `${((xPct + (step.toX ?? 72)) / 2)}%`;
          card.style.top = `${((yPct + (step.toY ?? 48)) / 2)}%`;
          overlay.append(card);
        }
      } else {
        const card = el('article', '', `dc-wb-node kind-${step.kind}`);
        card.dataset.wbStepId = step.stepId || '';
        card.style.left = `${Math.min(82, Math.max(2, xPct))}%`;
        card.style.top = `${Math.min(82, Math.max(2, yPct))}%`;
        card.style.borderColor = color;
        if (step.authorName) card.append(el('span', `${step.authorName}板书`, `dc-wb-author role-${step.authorRole || 'teacher'}`));
        if (step.title) card.append(el('strong', step.title, 'dc-wb-node-title'));
        if (step.text) {
          const bodyNode = el('div', '', 'dc-wb-node-body');
          if (step.kind === 'formula') renderLatexOrText(bodyNode, step.text);
          else bodyNode.textContent = step.text;
          card.append(bodyNode);
        }
        overlay.append(card);
      }
    }

    stage.append(svg, overlay);
    wrap.append(stage);

    const list = el('ol', '', 'dc-wb-step-list');
    for (const [idx, step] of shownSteps.entries()) {
      const prefix = step.authorName ? `【${step.authorName}】` : '';
      const li = el('li', `${prefix}${step.title ? step.title + '：' : ''}${step.text || step.kind}`, idx === shownSteps.length - 1 ? 'is-latest' : '');
      list.append(li);
    }
    wrap.append(list);
    container.append(wrap);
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
      if (a.type === 'whiteboard_step') return '正在板书';
      if (a.type === 'spotlight' || a.type === 'laser_point') return '指向重点';
      if (a.type === 'set_lab_state') return '操作实验';
    }
    if (turn.callOnStudent) return '正在点名';
    return '';
  }

  function renderDialogueTurns(turns, handlers = {}) {
    if (!Array.isArray(turns) || !turns.length) return null;
    const strip = el('div', '', 'dc-dialogue-turns');
    strip.setAttribute('aria-label', '多角色课堂你来我往对话');
    const castMap = new Map(resolveCast(handlers.cast).map(c => [c.id, c]));
    const castNameMap = new Map(resolveCast(handlers.cast).map(c => [c.name, c]));

    const barHead = el('div', '', 'dc-dialogue-strip-bar');
    barHead.append(el('span', `协同课堂 · ${turns.length} 次角色接力发言`, 'dc-dialogue-strip-meta'));
    if (handlers.onReplay) {
      const replayBtn = el('button', '重播本轮演出', 'dc-button dc-dialogue-replay');
      replayBtn.type = 'button';
      replayBtn.onclick = () => handlers.onReplay(strip, turns);
      barHead.append(replayBtn);
    }
    strip.append(barHead);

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

      const body = handlers.rich ? handlers.rich(turn.text || '') : el('p', turn.text || '', 'dc-dialogue-text');
      contentCol.append(body);
      if (turn.callOnStudent && handlers.onInterject) {
        const replyBtn = el('button', `回应 ${turn.speakerName || 'TA'}`, 'dc-button dc-dialogue-reply');
        replyBtn.type = 'button';
        replyBtn.onclick = () => handlers.onInterject(turn);
        contentCol.append(replyBtn);
      }
      card.append(avatarCol, contentCol);
      strip.append(card);
    }
    return strip;
  }

  let activeSequence = null;

  function skipDialogueSequence() {
    if (!activeSequence) return;
    activeSequence.skip();
  }

  function playDialogueSequence(turnKey, turns, strip, hooks = {}) {
    if (!Array.isArray(turns) || !turns.length) return;
    if (activeSequence && activeSequence.turnKey === turnKey && !hooks.forceReplay) return;
    if (activeSequence) activeSequence.abort();

    let cancelled = false, skipped = false, timer = 0;
    const cards = strip ? [...strip.querySelectorAll('.dc-dialogue-card')] : [];
    const castHost = hooks.castHost;
    hooks.onSequenceState?.(true);

    const finishAll = (executeRemainingActions) => {
      clearTimeout(timer);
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
      hooks.onSequenceState?.(false);
    };

    const ctrl = {
      turnKey,
      abort() { cancelled = true; clearTimeout(timer); hooks.onSequenceState?.(false); },
      skip() { skipped = true; cancelled = true; finishAll(true); }
    };
    activeSequence = {turnKey, controller: ctrl, skip: () => ctrl.skip(), abort: () => ctrl.abort()};

    const runStep = (idx) => {
      if (cancelled || skipped) return;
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
      if (idx + 1 >= turns.length) {
        timer = setTimeout(() => { if (!cancelled) finishAll(false); }, ttsEnabled ? 2200 : 750);
        if (ttsEnabled) speak(turn.text, turn.role, () => { if (!cancelled) finishAll(false); });
        return;
      }
      if (ttsEnabled) {
        speak(turn.text, turn.role, () => { if (!cancelled) runStep(idx + 1); });
      } else {
        const reduced = root.matchMedia?.('(prefers-reduced-motion: reduce)').matches;
        timer = setTimeout(() => runStep(idx + 1), reduced ? 120 : 900);
      }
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
    renderPblBoard,
    renderDialogueTurns,
    playDialogueSequence,
    skipDialogueSequence,
    playActions
  });
})(typeof globalThis === 'object' ? globalThis : this);
