/* OpenMAIC 启发式离线互动实验：思维导图、互动小游戏、Worker JS 沙箱、Canvas 2D 透视三维场景。 */
(function (root, factory) {
  const api = factory(root);
  if (typeof module === 'object' && module.exports) module.exports = api;
  else root.GangyiOpenmaicLabs = api;
})(typeof globalThis === 'object' ? globalThis : this, function (root) {
  'use strict';

  const types = ['mindmap_lab', 'quiz_game_lab', 'code_lab', 'scene3d_lab'];
  const forbiddenFields = ['score', 'scoringEligible', 'grade', 'mastered'];

  function reqText(obj, key, maxBytes) {
    if (!obj || typeof obj !== 'object' || typeof obj[key] !== 'string' || !obj[key].length || obj[key].length > maxBytes)
      throw new Error(`扩展互动缺少或字段无效：${key}`);
    return obj[key];
  }

  function optText(obj, key, maxBytes, fallback = '') {
    if (!obj || typeof obj !== 'object' || obj[key] === undefined || obj[key] === null) return fallback;
    if (typeof obj[key] !== 'string' || obj[key].length > maxBytes)
      throw new Error(`扩展互动文本字段无效：${key}`);
    return obj[key] || fallback;
  }

  function num(value, fallback, lo, hi) {
    const v = value === undefined || value === null ? fallback : value;
    if (typeof v !== 'number' || !Number.isFinite(v) || v < lo || v > hi)
      throw new Error('扩展互动数值参数超出范围。');
    return v;
  }

  function validateMindmapNode(node, depth, seenIds) {
    if (depth > 4) throw new Error('思维导图最多 4 层。');
    if (!node || typeof node !== 'object' || Array.isArray(node)) throw new Error('思维导图节点格式无效。');
    const id = reqText(node, 'id', 80);
    if (seenIds.has(id)) throw new Error(`思维导图节点重复：${id}`);
    seenIds.add(id);
    if (seenIds.size > 40) throw new Error('思维导图最多 40 个节点。');
    const out = {id, label: reqText(node, 'label', 160)};
    const note = optText(node, 'note', 600);
    if (note) out.note = note;
    const rawChildren = node.children ?? [];
    if (!Array.isArray(rawChildren)) throw new Error('思维导图子节点须为数组。');
    out.children = rawChildren.map(child => validateMindmapNode(child, depth + 1, seenIds));
    return out;
  }

  function collectMindmapIds(node, out = new Set()) {
    if (!node || typeof node !== 'object') return out;
    if (typeof node.id === 'string') out.add(node.id);
    for (const c of (node.children || [])) collectMindmapIds(c, out);
    return out;
  }

  function validate(source) {
    if (!source || !types.includes(source.type) || (source.schemaVersion !== undefined && source.schemaVersion !== 1))
      throw new Error('不支持的扩展互动类型。');
    if (source.type === 'mindmap_lab') {
      const rootInput = source.root || {
        id: 'root',
        label: optText(source, 'topic', 160, '核心概念梳理'),
        note: '点击节点查看说明，可折叠分支或配合老师讲解聚焦。',
        children: [
          {id: 'branch-1', label: '核心定义', note: '明确基本概念与适用条件', children: []},
          {id: 'branch-2', label: '常见误区', note: '区分易混淆概念', children: []}
        ]
      };
      const seenIds = new Set();
      const tree = validateMindmapNode(rootInput, 1, seenIds);
      const focusNodeId = optText(source, 'focusNodeId', 80, tree.id);
      if (!seenIds.has(focusNodeId)) throw new Error('mindmap_lab focusNodeId 不存在于节点树中。');
      return {
        type: 'mindmap_lab',
        schemaVersion: 1,
        topic: optText(source, 'topic', 200, tree.label),
        root: tree,
        focusNodeId
      };
    }
    if (source.type === 'quiz_game_lab') {
      const mode = optText(source, 'mode', 24, 'match');
      if (!['match', 'order', 'classify'].includes(mode)) throw new Error('quiz_game_lab 模式无效。');
      const prompt = optText(source, 'prompt', 400, '动手完成配对/排序/分类挑战');
      let categories = Array.isArray(source.categories) ? [...source.categories] : [];
      if (mode === 'classify') {
        if (!categories.length) categories = ['类别 A', '类别 B'];
        if (categories.length < 2 || categories.length > 6 || new Set(categories).size !== categories.length)
          throw new Error('classify 模式须提供 2 至 6 个不重复分类。');
      }
      let rawItems = Array.isArray(source.items) && source.items.length ? source.items : null;
      if (!rawItems) {
        rawItems = mode === 'classify'
          ? [{id: 'i1', label: '示例条目 1', category: categories[0]}, {id: 'i2', label: '示例条目 2', category: categories[1]}]
          : mode === 'order'
          ? [{id: 'i1', label: '第一步', rank: 1}, {id: 'i2', label: '第二步', rank: 2}]
          : [{id: 'i1', label: '概念 A', target: '含义 A'}, {id: 'i2', label: '概念 B', target: '含义 B'}];
      }
      if (rawItems.length < 2 || rawItems.length > 16) throw new Error('quiz_game_lab 需要 2 至 16 个条目。');
      const ids = new Set();
      const items = rawItems.map((it, idx) => {
        const id = reqText(it, 'id', 80);
        if (ids.has(id)) throw new Error(`小游戏条目标识重复：${id}`);
        ids.add(id);
        const clean = {id, label: reqText(it, 'label', 240)};
        if (mode === 'match') clean.target = reqText(it, 'target', 240);
        else if (mode === 'order') {
          const rank = it.rank ?? (idx + 1);
          if (!Number.isInteger(rank) || rank < 1 || rank > 16) throw new Error('排序序号无效。');
          clean.rank = rank;
        } else {
          const cat = reqText(it, 'category', 120);
          if (!categories.includes(cat)) throw new Error('条目分类不在 categories 中。');
          clean.category = cat;
        }
        return clean;
      });
      const out = {type: 'quiz_game_lab', schemaVersion: 1, mode, prompt, items};
      if (mode === 'classify') out.categories = categories;
      return out;
    }
    if (source.type === 'code_lab') {
      const language = optText(source, 'language', 24, 'javascript');
      if (language !== 'javascript') throw new Error('code_lab 目前仅支持 JavaScript 沙箱。');
      const starterCode = optText(source, 'starterCode', 4000,
        '// 编写一个函数并调用查看输出\nfunction solve(x) {\n  return x * 2;\n}\nsolve(5);');
      const hint = optText(source, 'hint', 600);
      const rawTests = source.tests ?? [];
      if (!Array.isArray(rawTests) || rawTests.length > 8) throw new Error('code_lab 自测用例最多 8 条。');
      const tests = rawTests.map(t => ({
        name: reqText(t, 'name', 160),
        expr: reqText(t, 'expr', 400),
        expected: reqText(t, 'expected', 400)
      }));
      const out = {type: 'code_lab', schemaVersion: 1, language, starterCode, tests};
      if (hint) out.hint = hint;
      return out;
    }
    const preset = optText(source, 'preset', 32, 'cube');
    if (!['cube', 'pyramid', 'prism', 'tetrahedron', 'water_mol', 'methane_mol', 'custom'].includes(preset))
      throw new Error('scene3d_lab 预设无效。');
    const highlightIds = Array.isArray(source.highlightIds) ? source.highlightIds.slice(0, 16) : [];
    const out = {
      type: 'scene3d_lab',
      schemaVersion: 1,
      preset,
      yaw: num(source.yaw, 28, -180, 180),
      pitch: num(source.pitch, 22, -89, 89),
      zoom: num(source.zoom, 1, 0.4, 3.0),
      showAxes: source.showAxes !== false,
      highlightIds
    };
    if (source.vertices) {
      if (!Array.isArray(source.vertices) || source.vertices.length > 32) throw new Error('三维顶点数量无效。');
      const seen = new Set();
      out.vertices = source.vertices.map(v => {
        const id = reqText(v, 'id', 40);
        if (seen.has(id)) throw new Error('三维顶点标识重复。');
        seen.add(id);
        return {
          id,
          x: num(v.x, 0, -20, 20),
          y: num(v.y, 0, -20, 20),
          z: num(v.z, 0, -20, 20),
          ...(v.label ? {label: String(v.label).slice(0, 60)} : {}),
          ...(v.color ? {color: String(v.color).slice(0, 32)} : {})
        };
      });
    } else if (preset === 'custom') {
      throw new Error('custom 三维场景必须提供 vertices。');
    }
    if (Array.isArray(source.edges)) out.edges = source.edges.slice(0, 64);
    if (Array.isArray(source.vectors)) out.vectors = source.vectors.slice(0, 8);
    return out;
  }

  function initial(config, contentVersion) {
    if (config.type === 'mindmap_lab')
      return {schemaVersion: 1, contentVersion, selectedNodeId: config.focusNodeId, collapsedIds: []};
    if (config.type === 'quiz_game_lab')
      return {schemaVersion: 1, contentVersion, answers: {}};
    if (config.type === 'code_lab')
      return {schemaVersion: 1, contentVersion, code: config.starterCode, passedCount: 0};
    return {
      schemaVersion: 1,
      contentVersion,
      preset: config.preset,
      yaw: config.yaw,
      pitch: config.pitch,
      zoom: config.zoom,
      showAxes: config.showAxes,
      highlightIds: [...config.highlightIds]
    };
  }

  function checkedState(source, state, contentVersion) {
    const config = validate(source);
    if (!Number.isSafeInteger(contentVersion) || contentVersion < 1 || !state || typeof state !== 'object' ||
        state.schemaVersion !== 1 || state.contentVersion !== contentVersion)
      throw new Error('扩展互动状态版本不匹配，请重新探索。');
    for (const f of forbiddenFields) {
      if (Object.hasOwn(state, f)) throw new Error('探索状态不能包含成绩字段。');
    }
    if (config.type === 'mindmap_lab') {
      const ids = collectMindmapIds(config.root);
      const selectedNodeId = optText(state, 'selectedNodeId', 80, config.focusNodeId);
      if (!ids.has(selectedNodeId)) throw new Error('所选思维导图节点不存在。');
      const collapsedIds = Array.isArray(state.collapsedIds)
        ? state.collapsedIds.filter(id => typeof id === 'string' && ids.has(id)).slice(0, 40)
        : [];
      return {schemaVersion: 1, contentVersion, selectedNodeId, collapsedIds};
    }
    if (config.type === 'quiz_game_lab') {
      if (!state.answers || typeof state.answers !== 'object' || Array.isArray(state.answers))
        throw new Error('小游戏作答对象无效。');
      const answers = {};
      for (const item of config.items) {
        if (Object.hasOwn(state.answers, item.id) && state.answers[item.id] !== '')
          answers[item.id] = state.answers[item.id];
      }
      return {schemaVersion: 1, contentVersion, answers};
    }
    if (config.type === 'code_lab') {
      const code = typeof state.code === 'string' ? state.code.slice(0, 8000) : config.starterCode;
      const passedCount = Number.isInteger(state.passedCount) && state.passedCount >= 0 && state.passedCount <= config.tests.length
        ? state.passedCount : 0;
      return {schemaVersion: 1, contentVersion, code, passedCount};
    }
    const preset = optText(state, 'preset', 32, config.preset);
    const hl = Array.isArray(state.highlightIds) ? state.highlightIds.map(String).slice(0, 16) : [...config.highlightIds];
    return {
      schemaVersion: 1,
      contentVersion,
      preset,
      yaw: num(state.yaw, config.yaw, -180, 180),
      pitch: num(state.pitch, config.pitch, -89, 89),
      zoom: num(state.zoom, config.zoom, 0.4, 3.0),
      showAxes: state.showAxes !== undefined ? Boolean(state.showAxes) : config.showAxes,
      highlightIds: hl
    };
  }

  function calculate(source, state, contentVersion) {
    const config = validate(source);
    const checked = checkedState(config, state, contentVersion);
    const out = {...checked, kind: 'exploration', scoringEligible: false, inputSource: 'browser_report', resultSource: 'program_calculation'};
    if (config.type === 'mindmap_lab') {
      const ids = collectMindmapIds(config.root);
      out.nodeCount = ids.size;
      out.collapsedCount = checked.collapsedIds.length;
    } else if (config.type === 'quiz_game_lab') {
      let correct = 0;
      for (const item of config.items) {
        const val = checked.answers[item.id];
        if (config.mode === 'match' && val === item.target) correct++;
        else if (config.mode === 'order' && Number(val) === item.rank) correct++;
        else if (config.mode === 'classify' && val === item.category) correct++;
      }
      out.correctCount = correct;
      out.totalCount = config.items.length;
      out.allMatched = correct === config.items.length;
    } else if (config.type === 'code_lab') {
      out.codeLength = checked.code.length;
      out.totalTests = config.tests.length;
    }
    return out;
  }

  function presetGeometry(config) {
    const p = config.preset;
    if (p === 'custom') return {vertices: config.vertices || [], edges: config.edges || [], vectors: config.vectors || []};
    if (p === 'pyramid') {
      return {
        vertices: [
          {id: 'A', x: -1.4, y: -1, z: -1.4, label: 'A'}, {id: 'B', x: 1.4, y: -1, z: -1.4, label: 'B'},
          {id: 'C', x: 1.4, y: -1, z: 1.4, label: 'C'}, {id: 'D', x: -1.4, y: -1, z: 1.4, label: 'D'},
          {id: 'P', x: 0, y: 1.7, z: 0, label: 'P', color: '#dc2626'}
        ],
        edges: [
          {from: 'A', to: 'B'}, {from: 'B', to: 'C'}, {from: 'C', to: 'D'}, {from: 'D', to: 'A'},
          {from: 'P', to: 'A'}, {from: 'P', to: 'B'}, {from: 'P', to: 'C'}, {from: 'P', to: 'D'}
        ],
        vectors: config.vectors || [{from: 'A', to: 'P', label: 'AP', color: '#2563eb'}]
      };
    }
    if (p === 'tetrahedron') {
      return {
        vertices: [
          {id: 'A', x: 0, y: 1.6, z: 0, label: 'A', color: '#2563eb'},
          {id: 'B', x: -1.4, y: -0.9, z: 1.0, label: 'B'},
          {id: 'C', x: 1.4, y: -0.9, z: 1.0, label: 'C'},
          {id: 'D', x: 0, y: -0.9, z: -1.4, label: 'D'}
        ],
        edges: [
          {from: 'A', to: 'B'}, {from: 'A', to: 'C'}, {from: 'A', to: 'D'},
          {from: 'B', to: 'C'}, {from: 'C', to: 'D'}, {from: 'D', to: 'B', dashed: true}
        ],
        vectors: config.vectors || []
      };
    }
    if (p === 'prism') {
      return {
        vertices: [
          {id: 'A', x: -1.3, y: -1.2, z: 0.9, label: 'A'}, {id: 'B', x: 1.3, y: -1.2, z: 0.9, label: 'B'},
          {id: 'C', x: 0, y: -1.2, z: -1.2, label: 'C'},
          {id: 'A1', x: -1.3, y: 1.2, z: 0.9, label: "A'"}, {id: 'B1', x: 1.3, y: 1.2, z: 0.9, label: "B'"},
          {id: 'C1', x: 0, y: 1.2, z: -1.2, label: "C'"}
        ],
        edges: [
          {from: 'A', to: 'B'}, {from: 'B', to: 'C'}, {from: 'C', to: 'A', dashed: true},
          {from: 'A1', to: 'B1'}, {from: 'B1', to: 'C1'}, {from: 'C1', to: 'A1'},
          {from: 'A', to: 'A1'}, {from: 'B', to: 'B1'}, {from: 'C', to: 'C1'}
        ],
        vectors: config.vectors || []
      };
    }
    if (p === 'water_mol') {
      return {
        vertices: [
          {id: 'O', x: 0, y: 0.35, z: 0, label: 'O (电负性强)', color: '#dc2626'},
          {id: 'H1', x: -1.25, y: -0.55, z: 0.15, label: 'H₁ (104.5°)', color: '#2563eb'},
          {id: 'H2', x: 1.25, y: -0.55, z: -0.15, label: 'H₂', color: '#2563eb'}
        ],
        edges: [{from: 'O', to: 'H1', label: '极性共价键'}, {from: 'O', to: 'H2'}],
        vectors: config.vectors || []
      };
    }
    if (p === 'methane_mol') {
      return {
        vertices: [
          {id: 'C', x: 0, y: 0, z: 0, label: 'C', color: '#1e293b'},
          {id: 'H1', x: 0, y: 1.5, z: 0, label: 'H₁', color: '#2563eb'},
          {id: 'H2', x: 1.4, y: -0.5, z: 0, label: 'H₂ (109.5°)', color: '#2563eb'},
          {id: 'H3', x: -0.7, y: -0.5, z: 1.2, label: 'H₃', color: '#2563eb'},
          {id: 'H4', x: -0.7, y: -0.5, z: -1.2, label: 'H₄', color: '#2563eb'}
        ],
        edges: [{from: 'C', to: 'H1'}, {from: 'C', to: 'H2'}, {from: 'C', to: 'H3'}, {from: 'C', to: 'H4'}],
        vectors: config.vectors || []
      };
    }
    return {
      vertices: [
        {id: 'A', x: -1, y: -1, z: -1, label: 'A'}, {id: 'B', x: 1, y: -1, z: -1, label: 'B'},
        {id: 'C', x: 1, y: -1, z: 1, label: 'C'}, {id: 'D', x: -1, y: -1, z: 1, label: 'D'},
        {id: 'A1', x: -1, y: 1, z: -1, label: "A'"}, {id: 'B1', x: 1, y: 1, z: -1, label: "B'"},
        {id: 'C1', x: 1, y: 1, z: 1, label: "C'"}, {id: 'D1', x: -1, y: 1, z: 1, label: "D'"}
      ],
      edges: [
        {from: 'A', to: 'B'}, {from: 'B', to: 'C'}, {from: 'C', to: 'D'}, {from: 'D', to: 'A', dashed: true},
        {from: 'A1', to: 'B1'}, {from: 'B1', to: 'C1'}, {from: 'C1', to: 'D1'}, {from: 'D1', to: 'A1'},
        {from: 'A', to: 'A1'}, {from: 'B', to: 'B1'}, {from: 'C', to: 'C1'}, {from: 'D', to: 'D1'}
      ],
      vectors: config.vectors || []
    };
  }

  function runSandboxedJs(code, tests, timeoutMs = 2000) {
    return new Promise(resolve => {
      if (typeof Worker === 'undefined' || typeof Blob === 'undefined' || typeof URL === 'undefined' || !URL.createObjectURL) {
        resolve({ok: false, logs: [], error: '当前运行环境不支持 Web Worker 沙箱。', testResults: []});
        return;
      }
      const workerSource = `'use strict';
self.fetch = undefined; self.XMLHttpRequest = undefined; self.WebSocket = undefined; self.importScripts = undefined;
self.onmessage = function(ev) {
  const { code, tests } = ev.data || {};
  const logs = [];
  const fmt = (v) => { try { return typeof v === 'string' ? v : JSON.stringify(v); } catch(_) { return String(v); } };
  const console = { log: (...args) => logs.push(args.map(fmt).join(' ')), error: (...args) => logs.push('[错误] ' + args.map(fmt).join(' ')), warn: (...args) => logs.push('[提示] ' + args.map(fmt).join(' ')) };
  try {
    const fn = new Function('console', '"use strict";\\n' + code + (tests && tests.length ? '\\nreturn [' + tests.map(t => '(() => String(' + t.expr + '))()').join(',') + '];' : ''));
    const ret = fn(console);
    const testResults = (tests || []).map((t, idx) => {
      const actual = Array.isArray(ret) ? String(ret[idx]) : '';
      return { name: t.name, expected: t.expected, actual, pass: actual === String(t.expected) };
    });
    self.postMessage({ ok: true, logs, result: !tests?.length && ret !== undefined ? fmt(ret) : '', testResults });
  } catch (err) {
    self.postMessage({ ok: false, logs, error: err && err.message ? err.message : String(err), testResults: [] });
  }
};`;
      let worker = null, blobUrl = '', settled = false;
      const timer = setTimeout(() => {
        if (settled) return;
        settled = true;
        try { worker?.terminate(); } catch (_) {}
        if (blobUrl) URL.revokeObjectURL(blobUrl);
        resolve({ok: false, logs: [], error: '执行超时（已超过 2 秒安全沙箱保护时间）', testResults: []});
      }, timeoutMs);
      try {
        blobUrl = URL.createObjectURL(new Blob([workerSource], {type: 'application/javascript'}));
        worker = new Worker(blobUrl);
        worker.onmessage = ev => {
          if (settled) return;
          settled = true;
          clearTimeout(timer);
          worker.terminate();
          URL.revokeObjectURL(blobUrl);
          resolve(ev.data || {ok: false, logs: [], error: '无返回结果', testResults: []});
        };
        worker.onerror = ev => {
          if (settled) return;
          settled = true;
          clearTimeout(timer);
          worker.terminate();
          URL.revokeObjectURL(blobUrl);
          resolve({ok: false, logs: [], error: ev?.message || '脚本执行出错', testResults: []});
        };
        worker.postMessage({code, tests});
      } catch (err) {
        clearTimeout(timer);
        if (blobUrl) URL.revokeObjectURL(blobUrl);
        resolve({ok: false, logs: [], error: err?.message || '沙箱创建失败', testResults: []});
      }
    });
  }

  function mount(host, source, options = {}) {
    const config = validate(source);
    const contentVersion = options.contentVersion;
    let state = initial(config, contentVersion);
    if (options.state) {
      try { state = checkedState(config, options.state, contentVersion); } catch (_) {}
    }
    const doc = host.ownerDocument;
    const controller = new AbortController();
    const node = (tag, text = '', className = '') => {
      const el = doc.createElement(tag);
      if (text) el.textContent = text;
      if (className) el.className = className;
      return el;
    };
    const frame = node('section', '', 'il-lab il-openmaic-lab');
    frame.dataset.labType = config.type;
    if (options.mediaId) frame.dataset.mediaId = options.mediaId;

    const instructions = {
      mindmap_lab: '点击节点展开或收起分支，查看当前概念要点，梳理知识网络。',
      quiz_game_lab: `${config.prompt}（探索挑战，不直接计入正式考试成绩）`,
      code_lab: '在安全沙箱中编写并运行 JavaScript 代码；如含自测用例可验证输出是否符合预期。',
      scene3d_lab: '拖拽画布旋转三维视角，或调节方位角/俯仰角/缩放查看立体几何与分子结构。'
    };
    frame.append(node('p', instructions[config.type], 'il-instruction'));

    const body = node('div', '', 'il-openmaic-body');
    const readout = node('p', '', 'il-lab-result');
    readout.setAttribute('role', 'status');
    readout.setAttribute('aria-live', 'polite');
    const actionsRow = node('div', '', 'il-actions il-openmaic-actions');
    const resetBtn = node('button', '重置探索', 'dc-button');
    resetBtn.type = 'button';
    actionsRow.append(resetBtn);
    if (typeof options.onExplain === 'function') {
      const explainBtn = node('button', '请 AI 结合当前操作讲解', 'dc-button dc-primary');
      explainBtn.type = 'button';
      explainBtn.addEventListener('click', () => options.onExplain(getState()), {signal: controller.signal});
      actionsRow.append(explainBtn);
    }
    frame.append(body, readout, actionsRow);
    host.append(frame);

    const getState = () => checkedState(config, state, contentVersion);
    const emitChange = (kind = 'change') => {
      const checked = getState();
      state = checked;
      render();
      options.onChange?.(checked, {kind});
    };

    let render = () => {};

    if (config.type === 'mindmap_lab') {
      const wrap = node('div', '', 'il-mindmap');
      const detail = node('div', '', 'il-mindmap-detail');
      wrap.append(detail);
      const treeBox = node('div', '', 'il-mindmap-tree');
      wrap.prepend(treeBox);
      body.append(wrap);

      const findNode = (n, id) => {
        if (n.id === id) return n;
        for (const c of n.children || []) { const f = findNode(c, id); if (f) return f; }
        return null;
      };
      const buildBranch = (n, depth) => {
        const li = node('li', '', 'il-mindmap-item');
        const row = node('div', '', 'il-mindmap-row');
        const hasKids = (n.children || []).length > 0;
        const isCollapsed = state.collapsedIds.includes(n.id);
        if (hasKids) {
          const tog = node('button', isCollapsed ? '+' : '−', 'il-mindmap-toggle');
          tog.type = 'button';
          tog.setAttribute('aria-label', isCollapsed ? `展开 ${n.label}` : `收起 ${n.label}`);
          tog.addEventListener('click', () => {
            const set = new Set(state.collapsedIds);
            if (set.has(n.id)) set.delete(n.id); else set.add(n.id);
            state.collapsedIds = [...set];
            emitChange();
          }, {signal: controller.signal});
          row.append(tog);
        }
        const btn = node('button', n.label, `il-mindmap-node depth-${depth}${state.selectedNodeId === n.id ? ' is-selected' : ''}`);
        btn.type = 'button';
        btn.dataset.nodeId = n.id;
        btn.addEventListener('click', () => { state.selectedNodeId = n.id; emitChange(); }, {signal: controller.signal});
        row.append(btn);
        li.append(row);
        if (hasKids && !isCollapsed) {
          const ul = node('ul', '', 'il-mindmap-children');
          for (const c of n.children) ul.append(buildBranch(c, depth + 1));
          li.append(ul);
        }
        return li;
      };
      render = () => {
        treeBox.replaceChildren();
        const rootUl = node('ul', '', 'il-mindmap-root');
        rootUl.append(buildBranch(config.root, 1));
        treeBox.append(rootUl);
        const sel = findNode(config.root, state.selectedNodeId) || config.root;
        detail.replaceChildren(
          node('strong', `当前聚焦：${sel.label}`),
          node('p', sel.note || '可继续点击其他节点比较关联。')
        );
        const calc = calculate(config, state, contentVersion);
        readout.textContent = `思维导图共 ${calc.nodeCount} 个节点，已聚焦「${sel.label}」。`;
      };
    } else if (config.type === 'quiz_game_lab') {
      const box = node('div', '', `il-quiz-game mode-${config.mode}`);
      body.append(box);
      const targets = config.mode === 'match'
        ? [...new Set(config.items.map(i => i.target))]
        : config.mode === 'classify' ? config.categories : config.items.map((_, idx) => idx + 1);

      render = () => {
        box.replaceChildren();
        for (const item of config.items) {
          const row = node('div', '', 'il-quiz-item');
          row.append(node('span', item.label, 'il-quiz-label'));
          const sel = doc.createElement('select');
          sel.setAttribute('aria-label', `${item.label} 的选择`);
          const emptyOpt = node('option', '请选择…');
          emptyOpt.value = '';
          sel.append(emptyOpt);
          for (const t of targets) {
            const opt = node('option', config.mode === 'order' ? `第 ${t} 步` : String(t));
            opt.value = String(t);
            if (String(state.answers[item.id] ?? '') === String(t)) opt.selected = true;
            sel.append(opt);
          }
          sel.addEventListener('change', () => {
            const next = {...state.answers};
            if (!sel.value) delete next[item.id];
            else next[item.id] = config.mode === 'order' ? Number(sel.value) : sel.value;
            state.answers = next;
            emitChange();
          }, {signal: controller.signal});
          row.append(sel);
          const cur = state.answers[item.id];
          if (cur !== undefined && cur !== '') {
            const isOk = (config.mode === 'match' && cur === item.target) ||
              (config.mode === 'order' && Number(cur) === item.rank) ||
              (config.mode === 'classify' && cur === item.category);
            row.append(node('span', isOk ? '匹配' : '再想想', `il-quiz-mark ${isOk ? 'ok' : 'retry'}`));
          }
          box.append(row);
        }
        const calc = calculate(config, state, contentVersion);
        readout.textContent = `已完成 ${Object.keys(state.answers).length}/${calc.totalCount} 项，当前吻合 ${calc.correctCount}/${calc.totalCount} 项。`;
      };
    } else if (config.type === 'code_lab') {
      const wrap = node('div', '', 'il-code-lab');
      const editor = doc.createElement('textarea');
      editor.className = 'il-code-editor';
      editor.rows = 7;
      editor.spellcheck = false;
      editor.setAttribute('aria-label', 'JavaScript 代码编辑区');
      const bar = node('div', '', 'il-code-bar');
      const runBtn = node('button', '运行沙箱', 'dc-button dc-primary');
      runBtn.type = 'button';
      const testBtn = config.tests.length ? node('button', `运行自测 (${config.tests.length})`, 'dc-button') : null;
      if (testBtn) testBtn.type = 'button';
      const outPre = node('pre', '点击「运行沙箱」在隔离 Worker 中执行代码。', 'il-code-output');
      bar.append(runBtn);
      if (testBtn) bar.append(testBtn);
      if (config.hint) wrap.append(node('p', `思路提示：${config.hint}`, 'il-code-hint'));
      wrap.append(editor, bar, outPre);
      body.append(wrap);

      editor.addEventListener('input', () => {
        state.code = editor.value.slice(0, 8000);
        options.onChange?.(getState(), {kind: 'change'});
      }, {signal: controller.signal});

      const execCode = async (withTests) => {
        runBtn.disabled = true;
        if (testBtn) testBtn.disabled = true;
        outPre.textContent = '沙箱执行中…';
        const res = await runSandboxedJs(editor.value, withTests ? config.tests : []);
        runBtn.disabled = false;
        if (testBtn) testBtn.disabled = false;
        const lines = [...(res.logs || [])];
        if (res.result) lines.push(`返回值：${res.result}`);
        if (res.error) lines.push(`运行异常：${res.error}`);
        if (res.testResults?.length) {
          let passCount = 0;
          for (const t of res.testResults) {
            if (t.pass) passCount++;
            lines.push(`${t.pass ? '[通过]' : '[未通过]'} ${t.name} -> 实际: ${t.actual}（期望: ${t.expected}）`);
          }
          state.passedCount = passCount;
        }
        outPre.textContent = lines.length ? lines.join('\n') : '执行完成，无控制台输出。';
        emitChange();
      };
      runBtn.addEventListener('click', () => execCode(false), {signal: controller.signal});
      if (testBtn) testBtn.addEventListener('click', () => execCode(true), {signal: controller.signal});

      render = () => {
        if (editor.value !== state.code) editor.value = state.code;
        readout.textContent = config.tests.length
          ? `代码长度 ${state.code.length} 字符；最近自测通过 ${state.passedCount}/${config.tests.length} 项。`
          : `代码长度 ${state.code.length} 字符（仅在隔离 Worker 沙箱内运行）。`;
      };
    } else {
      const wrap = node('div', '', 'il-scene3d');
      const canvas = doc.createElement('canvas');
      canvas.width = 440;
      canvas.height = 280;
      canvas.className = 'il-scene3d-canvas';
      canvas.setAttribute('aria-label', '三维交互视图，可拖拽旋转');
      const ctrls = node('div', '', 'il-scene3d-controls');

      const makeSlider = (label, min, max, step, getVal, setVal) => {
        const l = node('label', '', 'il-lab-control');
        const span = node('span', label);
        const inp = doc.createElement('input');
        inp.type = 'range'; inp.min = String(min); inp.max = String(max); inp.step = String(step);
        inp.value = String(getVal());
        const out = node('output', String(getVal()));
        inp.addEventListener('input', () => {
          setVal(Number(inp.value));
          out.textContent = inp.value;
          drawScene();
          options.onChange?.(getState(), {kind: 'change'});
        }, {signal: controller.signal});
        l.append(span, inp, out);
        ctrls.append(l);
        return {inp, out, sync: v => { inp.value = String(v); out.textContent = String(v); }};
      };
      const yawUi = makeSlider('方位角', -180, 180, 1, () => state.yaw, v => { state.yaw = v; });
      const pitchUi = makeSlider('俯仰角', -89, 89, 1, () => state.pitch, v => { state.pitch = v; });
      const zoomUi = makeSlider('缩放', 0.5, 2.5, 0.1, () => state.zoom, v => { state.zoom = v; });
      const axesLabel = node('label', '', 'il-scene3d-axes');
      const axesChk = doc.createElement('input');
      axesChk.type = 'checkbox'; axesChk.checked = state.showAxes;
      axesChk.addEventListener('change', () => { state.showAxes = axesChk.checked; emitChange(); }, {signal: controller.signal});
      axesLabel.append(axesChk, node('span', '显示坐标轴'));
      ctrls.append(axesLabel);
      wrap.append(canvas, ctrls);
      body.append(wrap);

      let dragging = false, lastX = 0, lastY = 0;
      canvas.addEventListener('pointerdown', e => { dragging = true; lastX = e.clientX; lastY = e.clientY; canvas.setPointerCapture?.(e.pointerId); }, {signal: controller.signal});
      canvas.addEventListener('pointermove', e => {
        if (!dragging) return;
        const dx = e.clientX - lastX, dy = e.clientY - lastY;
        lastX = e.clientX; lastY = e.clientY;
        state.yaw = Math.max(-180, Math.min(180, Math.round(state.yaw + dx * 0.7)));
        state.pitch = Math.max(-89, Math.min(89, Math.round(state.pitch + dy * 0.5)));
        yawUi.sync(state.yaw); pitchUi.sync(state.pitch);
        drawScene();
      }, {signal: controller.signal});
      const stopDrag = () => { if (!dragging) return; dragging = false; emitChange(); };
      canvas.addEventListener('pointerup', stopDrag, {signal: controller.signal});
      canvas.addEventListener('pointercancel', stopDrag, {signal: controller.signal});

      function projectPt(pt, radYaw, radPitch, scale, cx, cy) {
        const cyaw = Math.cos(radYaw), syaw = Math.sin(radYaw);
        const cp = Math.cos(radPitch), sp = Math.sin(radPitch);
        const x1 = pt.x * cyaw - pt.z * syaw;
        const z1 = pt.x * syaw + pt.z * cyaw;
        const y2 = pt.y * cp - z1 * sp;
        const z2 = pt.y * sp + z1 * cp;
        const dist = 6.5;
        const k = dist / Math.max(1.2, dist - z2);
        return {x: cx + x1 * scale * k, y: cy - y2 * scale * k, z: z2};
      }

      function drawScene() {
        const ctx = canvas.getContext('2d');
        if (!ctx) return;
        const w = canvas.width, h = canvas.height, cx = w / 2, cy = h / 2;
        ctx.clearRect(0, 0, w, h);
        const geom = presetGeometry({...config, preset: state.preset || config.preset});
        const ry = state.yaw * Math.PI / 180, rp = state.pitch * Math.PI / 180;
        const scale = 58 * state.zoom;
        const projMap = new Map();
        for (const v of geom.vertices) projMap.set(v.id, {...v, ...projectPt(v, ry, rp, scale, cx, cy)});

        if (state.showAxes) {
          const origin = projectPt({x: 0, y: 0, z: 0}, ry, rp, scale, cx, cy);
          for (const [axisPt, color, label] of [
            [{x: 2.1, y: 0, z: 0}, '#dc2626', 'X'],
            [{x: 0, y: 2.1, z: 0}, '#16a34a', 'Y'],
            [{x: 0, y: 0, z: 2.1}, '#2563eb', 'Z']
          ]) {
            const p = projectPt(axisPt, ry, rp, scale, cx, cy);
            ctx.save(); ctx.strokeStyle = color; ctx.globalAlpha = 0.55; ctx.lineWidth = 1.5;
            ctx.beginPath(); ctx.moveTo(origin.x, origin.y); ctx.lineTo(p.x, p.y); ctx.stroke();
            ctx.fillStyle = color; ctx.font = '12px sans-serif'; ctx.fillText(label, p.x + 4, p.y - 4); ctx.restore();
          }
        }
        for (const e of geom.edges) {
          const a = projMap.get(e.from), b = projMap.get(e.to);
          if (!a || !b) continue;
          ctx.save();
          ctx.strokeStyle = '#334155';
          ctx.lineWidth = 2;
          if (e.dashed) ctx.setLineDash([5, 4]);
          ctx.beginPath(); ctx.moveTo(a.x, a.y); ctx.lineTo(b.x, b.y); ctx.stroke();
          if (e.label) { ctx.fillStyle = '#475569'; ctx.font = '11px sans-serif'; ctx.fillText(e.label, (a.x + b.x) / 2 + 4, (a.y + b.y) / 2 - 4); }
          ctx.restore();
        }
        for (const vec of (geom.vectors || [])) {
          const a = projMap.get(vec.from), b = projMap.get(vec.to);
          if (!a || !b) continue;
          ctx.save(); ctx.strokeStyle = vec.color || '#2563eb'; ctx.fillStyle = vec.color || '#2563eb'; ctx.lineWidth = 2.6;
          ctx.beginPath(); ctx.moveTo(a.x, a.y); ctx.lineTo(b.x, b.y); ctx.stroke();
          const ang = Math.atan2(b.y - a.y, b.x - a.x);
          ctx.beginPath(); ctx.moveTo(b.x, b.y);
          ctx.lineTo(b.x - 10 * Math.cos(ang - 0.35), b.y - 10 * Math.sin(ang - 0.35));
          ctx.lineTo(b.x - 10 * Math.cos(ang + 0.35), b.y - 10 * Math.sin(ang + 0.35));
          ctx.closePath(); ctx.fill();
          if (vec.label) { ctx.font = 'bold 12px sans-serif'; ctx.fillText(vec.label, (a.x + b.x) / 2 + 6, (a.y + b.y) / 2); }
          ctx.restore();
        }
        const sorted = [...projMap.values()].sort((u, v) => u.z - v.z);
        for (const v of sorted) {
          const hl = state.highlightIds.includes(v.id);
          ctx.save();
          ctx.beginPath();
          ctx.arc(v.x, v.y, hl ? 8 : 5.5, 0, Math.PI * 2);
          ctx.fillStyle = hl ? '#f59e0b' : (v.color || '#3d61ce');
          ctx.fill();
          if (hl) { ctx.lineWidth = 2; ctx.strokeStyle = '#78350f'; ctx.stroke(); }
          ctx.fillStyle = '#0f172a'; ctx.font = hl ? 'bold 12px sans-serif' : '12px sans-serif';
          ctx.fillText(v.label || v.id, v.x + 9, v.y + 4);
          ctx.restore();
        }
      }

      render = () => {
        yawUi.sync(state.yaw); pitchUi.sync(state.pitch); zoomUi.sync(state.zoom);
        axesChk.checked = state.showAxes;
        drawScene();
        readout.textContent = `三维场景：${state.preset}；视角 方位 ${state.yaw}° / 俯仰 ${state.pitch}° / 缩放 ${state.zoom}x。`;
      };
    }

    resetBtn.addEventListener('click', () => {
      state = initial(config, contentVersion);
      emitChange('reset');
    }, {signal: controller.signal});

    doc.addEventListener('gangyi:lab-demo-state', ev => {
      const detail = ev?.detail;
      if (!detail || !detail.patch || (options.mediaId && detail.mediaId !== options.mediaId)) return;
      try {
        state = checkedState(config, {...state, ...detail.patch, schemaVersion: 1, contentVersion}, contentVersion);
        render();
        options.onChange?.(state, {kind: 'stage_demo'});
      } catch (_) {}
    }, {signal: controller.signal});

    render();
    return {
      getState,
      destroy() { controller.abort(); frame.remove(); }
    };
  }

  return Object.freeze({types: Object.freeze(types), validate, checkedState, calculate, mount});
});
