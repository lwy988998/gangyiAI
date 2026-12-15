/* 主题和本课上下文只使用页面现有数据，切换外观不会触发教学任务。 */
(() => {
  'use strict';
  const themeKey = 'gy-workspace-theme';
  const revisionsKey = 'gy-show-ai-revisions';
  const root = document.documentElement;
  // 跨文档导航仍由浏览器负责，后退和返回上级页面时反向翻页。
  window.addEventListener('pagereveal', event => {
    if (!event.viewTransition) return;
    const from = window.navigation?.activation?.from;
    const to = window.navigation?.currentEntry;
    const back = from && to && (from.index > to.index ||
      (location.pathname === '/' && new URL(from.url, location.href).pathname !== '/'));
    root.toggleAttribute('data-gy-back', Boolean(back));
  });
  let themeButton;
  let revisionsButton;
  let learningToolbar;
  let initial;
  let initialRevisions;
  try { initial = localStorage.getItem(themeKey); } catch (_) {}
  try { initialRevisions = localStorage.getItem(revisionsKey); } catch (_) {}
  const applyTheme = value => {
    const dark = value === 'dark';
    root.dataset.workspaceTheme = dark ? 'dark' : 'light';
    if (themeButton) {
      themeButton.textContent = dark ? '浅色' : '深色';
      themeButton.setAttribute('aria-pressed', String(dark));
    }
    const color = document.querySelector('meta[name=theme-color]');
    if (color) color.content = dark ? '#141d2c' : '#f6f8fc';
  };
  const readRevisions = () => {
    try { return localStorage.getItem(revisionsKey) === 'true'; } catch (_) { return false; }
  };
  const applyRevisions = value => {
    const on = Boolean(value);
    root.dataset.showAiRevisions = on ? 'true' : 'false';
    if (revisionsButton) {
      revisionsButton.textContent = on ? '显示 AI 修正：开' : '显示 AI 修正：关';
      revisionsButton.setAttribute('aria-pressed', String(on));
    }
  };
  applyTheme(initial);
  applyRevisions(initialRevisions === 'true');
  document.addEventListener('DOMContentLoaded', () => {
    const header = document.querySelector('.dark-nav-shell, .my-ai-top, .labs-header');
    if (!header) return;
    themeButton = document.createElement('button');
    themeButton.type = 'button';
    themeButton.className = 'gy-theme-toggle';
    themeButton.setAttribute('aria-label', '深色主题');
    themeButton.title = '切换课堂外观';
    themeButton.addEventListener('click', () => {
      const next = root.dataset.workspaceTheme === 'dark' ? 'light' : 'dark';
      applyTheme(next);
      try { localStorage.setItem(themeKey, next); } catch (_) {}
    });
    revisionsButton = document.createElement('button');
    revisionsButton.type = 'button';
    revisionsButton.id = 'gy-revisions-toggle';
    revisionsButton.className = 'gy-revisions-toggle';
    revisionsButton.title = '控制是否展示 AI 流式修正过程与改动对比，默认关闭';
    revisionsButton.addEventListener('click', () => {
      const next = !readRevisions();
      if (window.GangyiAgent?.setShowRevisionsEnabled) {
        window.GangyiAgent.setShowRevisionsEnabled(next);
      } else {
        try { localStorage.setItem(revisionsKey, String(next)); } catch (_) {}
        applyRevisions(next);
        try { window.dispatchEvent(new CustomEvent('gy:show-ai-revisions-change', {detail: {enabled: next}})); } catch (_) {}
      }
    });
    const mobile = header.querySelector('.dark-mobile-nav');
    if (mobile) {
      document.addEventListener('click', event => {
        if (mobile.open && !mobile.contains(event.target)) mobile.open = false;
      });
    }
    const side = document.querySelector('.my-ai-sidebar nav');
    if (side) addSectionIcons(side);
    const current = side?.querySelector('.is-active, [aria-current=page]');
    if (current && side.scrollWidth > side.clientWidth) {
      side.scrollLeft += current.getBoundingClientRect().left - side.getBoundingClientRect().left
        - (side.clientWidth - current.offsetWidth) / 2;
    }
    if (learningToolbar) learningToolbar.settings.append(themeButton, revisionsButton);
    else if (header.classList.contains('my-ai-top') && 'showPopover' in HTMLElement.prototype) {
      const menu = document.createElement('div');
      menu.id = 'gy-display-options';
      menu.popover = 'auto';
      const toggle = document.createElement('button');
      toggle.type = 'button';
      toggle.className = 'gy-display-toggle';
      toggle.setAttribute('popovertarget', menu.id);
      toggle.setAttribute('aria-label', '显示设置');
      toggle.innerHTML = '<svg aria-hidden="true" width="21" height="21" viewBox="0 0 24 24" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" fill="none"><path d="M3 7h4m4 0h10M3 17h10m4 0h4"/><circle cx="9" cy="7" r="2"/><circle cx="15" cy="17" r="2"/></svg>';
      const compact = matchMedia('(max-width:780px)');
      const place = () => {
        if (compact.matches) {
          menu.append(themeButton, revisionsButton);
          header.append(toggle, menu);
        } else {
          header.append(themeButton, revisionsButton);
          toggle.remove();
          menu.remove();
        }
      };
      place();
      compact.addEventListener('change', place);
    }
    else if (mobile) mobile.before(themeButton, revisionsButton);
    else header.append(themeButton, revisionsButton);
    applyTheme(root.dataset.workspaceTheme);
    applyRevisions(readRevisions());
    enableQuickNavigation(header);
  });
  window.addEventListener('storage', event => {
    if (event.key === themeKey) applyTheme(event.newValue);
    if (event.key === revisionsKey) applyRevisions(event.newValue === 'true');
  });
  window.addEventListener('gy:show-ai-revisions-change', event => {
    applyRevisions(Boolean(event?.detail?.enabled));
  });

  // 只提供页面跳转，避免搜索或回车触发任何生成、提交和删除操作。
  function enableQuickNavigation(header) {
    if (!window.HTMLDialogElement?.prototype.showModal) return;
    const places = [
      ['首页', '/', '新建课程'],
      ['我的课程', '/my-courses', '全部课程与复习'],
      ['当前课程', '/current-course', '回到课堂'],
      ['AI 导师', '/ask', '提问与讲解'],
      ['AI 管家', '/my-ai/chat', '聊天记录与偏好'],
      ['试卷讲解', '/exam-explanations', '导入与核对试卷'],
      ['资料与知识库', '/my-ai/library', '查找学习资料'],
      ['学习计划', '/my-ai/plan', '安排学习时间'],
      ['学习报告', '/my-ai/reports', '查看学习画像'],
      ['AI 任务', '/my-ai/tasks', '进度与重试'],
      ['软件设置', '/my-ai/settings', '我的 AI']
    ];
    const trigger = document.createElement('button');
    trigger.type = 'button';
    trigger.className = 'gy-quick-open';
    trigger.setAttribute('aria-haspopup', 'dialog');
    trigger.setAttribute('aria-keyshortcuts', 'Control+k Meta+k');
    trigger.innerHTML = '<svg width="17" height="17" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><circle cx="10" cy="10" r="7"/><path d="m16 16 5 5"/></svg>快速导航 <kbd>Ctrl K</kbd>';
    const home = document.querySelector('.home-intro');
    if (home) home.append(trigger);
    else if (learningToolbar) learningToolbar.toggle.before(trigger);
    else if (themeButton.parentNode === header) themeButton.before(trigger);
    else header.append(trigger);

    const dialog = document.createElement('dialog');
    dialog.id = 'gy-quick-nav';
    dialog.setAttribute('aria-label', '快速导航');
    dialog.innerHTML = '<div><input autofocus type="text" role="combobox" aria-label="搜索页面" aria-expanded="true" aria-autocomplete="list" aria-controls="gy-destinations" autocomplete="off" placeholder="搜索课程、AI、资料或设置"><button type="button" aria-label="关闭快速导航">Esc</button></div>' +
      '<div id="gy-destinations" role="listbox" aria-label="页面"></div><p role="status" hidden>没有匹配的页面，请换个关键词。</p><footer>↑ ↓ 选择　 Enter 打开　 Esc 关闭</footer>';
    const field = dialog.querySelector('input');
    const results = dialog.querySelector('[role=listbox]');
    const empty = dialog.querySelector('p');
    let index = 0;
    function select(next) {
      const items = results.children;
      if (!items.length) return;
      items[index]?.setAttribute('aria-selected', 'false');
      index = (next + items.length) % items.length;
      const active = items[index];
      active.setAttribute('aria-selected', 'true');
      field.setAttribute('aria-activedescendant', active.id);
      active.scrollIntoView({block:'nearest'});
    }
    function search() {
      const term = field.value.toLowerCase().replace(/\s/g, '');
      results.replaceChildren();
      field.removeAttribute('aria-activedescendant');
      for (const [name, path, hint] of places) {
        if (!(name + hint).toLowerCase().replace(/\s/g, '').includes(term)) continue;
        const item = document.createElement('a');
        item.id = 'gy-go-' + results.childElementCount;
        item.href = path;
        item.tabIndex = -1;
        item.setAttribute('role', 'option');
        item.textContent = name;
        const note = document.createElement('span');
        note.textContent = hint;
        item.append(note);
        results.append(item);
      }
      empty.hidden = Boolean(results.childElementCount);
      select(0);
    }
    function open() {
      if (dialog.open || document.querySelector('dialog[open]')) return;
      if (!dialog.isConnected) document.body.append(dialog);
      field.value = '';
      dialog.showModal();
      search();
    }
    trigger.addEventListener('click', open);
    dialog.querySelector('button').addEventListener('click', () => dialog.close());
    dialog.addEventListener('click', event => {
      if (event.target === dialog || event.target.closest('a')) dialog.close();
    });
    field.addEventListener('input', search);
    field.addEventListener('keydown', event => {
      if (event.isComposing || event.keyCode === 229) return;
      if (event.key === 'ArrowDown' || event.key === 'ArrowUp') {
        event.preventDefault();
        select(index + (event.key === 'ArrowDown' ? 1 : -1));
      } else if (event.key === 'Enter' && !event.repeat) {
        event.preventDefault();
        results.children[index]?.click();
      }
    });
    document.addEventListener('keydown', event => {
      if (event.defaultPrevented || event.isComposing || event.altKey || event.shiftKey ||
          !(event.ctrlKey || event.metaKey) || event.key.toLowerCase() !== 'k' ||
          !matchMedia('(min-width:901px)').matches) return;
      event.preventDefault();
      if (!event.repeat) dialog.open ? dialog.close() : open();
    });
  }

  // 复用当前页面的链接与操作节点，保留原有路由、状态和事件监听。
  function compactToolbar(title) {
    if (learningToolbar) return learningToolbar;
    const shell = document.querySelector('.site-header .dark-nav-shell');
    if (!shell || !title) return null;
    const panel = document.createElement('div');
    panel.className = 'gy-learning-menu';
    panel.id = 'learning-workspace-menu';
    panel.setAttribute('popover', 'auto');
    panel.setAttribute('aria-label', '学习工作台操作');
    const toggle = document.createElement('button');
    toggle.type = 'button';
    toggle.className = 'gy-learning-menu-toggle';
    toggle.textContent = '操作菜单';
    toggle.setAttribute('popovertarget', panel.id);
    toggle.setAttribute('aria-expanded', 'false');
    panel.addEventListener('toggle', () => {
      toggle.setAttribute('aria-expanded', String(panel.matches(':popover-open')));
    });
    const navigation = document.createElement('nav');
    navigation.className = 'gy-learning-menu-links';
    navigation.setAttribute('aria-label', '全站导航');
    const brand = shell.querySelector('.dark-brand');
    if (brand) {
      brand.setAttribute('aria-label', '首页');
      navigation.append(brand);
    }
    const paths = new Set(brand ? ['/'] : []);
    for (const link of shell.querySelectorAll('.dark-nav-links a, .dark-mobile-nav a, .dark-nav-cta')) {
      const path = link.getAttribute('href') || (link.hasAttribute('data-current-course-link') && '/current-course');
      if (!path || paths.has(path)) continue;
      paths.add(path);
      navigation.append(link);
    }
    if (!paths.has('/exam-explanations')) {
      const link = document.createElement('a');
      link.href = '/exam-explanations';
      link.textContent = '试卷讲解';
      navigation.append(link);
    }
    const site = document.createElement('details');
    const siteTitle = document.createElement('summary');
    siteTitle.textContent = '全站导航与设置';
    const settings = document.createElement('div');
    settings.className = 'gy-learning-menu-settings';
    const activity = document.getElementById('learning-navigation');
    if (activity) settings.append(activity);
    if (themeButton) settings.append(themeButton);
    if (revisionsButton) settings.append(revisionsButton);
    site.append(siteTitle, navigation, settings);
    panel.append(site);
    title.classList.add('gy-learning-title');
    const labelTitle = () => { title.title = title.textContent; };
    labelTitle();
    new MutationObserver(labelTitle).observe(title, {childList: true, characterData: true, subtree: true});
    const quick = shell.querySelector('.gy-quick-open');
    shell.replaceChildren(title, toggle, panel);
    if (quick) toggle.before(quick);
    const logo = brand?.querySelector('img');
    if (logo) {
      const home = document.createElement('a');
      home.className = 'gy-workspace-home';
      home.href = '/';
      home.setAttribute('aria-label', '返回首页');
      home.title = '返回首页';
      home.append(logo.cloneNode(false));
      shell.prepend(home);
    }
    document.body.classList.add('gy-compact-workspace');
    const close = () => {
      if (panel.matches(':popover-open')) panel.hidePopover();
    };
    panel.addEventListener('click', event => {
      const action = event.target.closest('a[href], button');
      if (action && !event.defaultPrevented && !action.closest('[data-menu-keep-open]')) close();
    });
    learningToolbar = {
      panel, toggle, settings, close,
      append(...nodes) { site.before(...nodes.filter(Boolean)); },
      disclose(label, ...nodes) {
        const details = document.createElement('details');
        const summary = document.createElement('summary');
        summary.textContent = label;
        details.append(summary, ...nodes.filter(Boolean));
        return details;
      }
    };
    settings.dataset.menuKeepOpen = '';
    return learningToolbar;
  }

  function contextPanel(trigger, aside, movable, onToggle) {
    const small = window.matchMedia('(max-width:1000px)');
    const originals = movable.filter(Boolean).map(node => ({node, mark: document.createComment('课堂上下文原位置')}));
    const titleId = aside.id + '-title';
    const title = document.createElement('h2');
    title.id = titleId;
    title.textContent = '本课上下文';
    const closeButton = document.createElement('button');
    closeButton.className = 'gy-context-close';
    closeButton.type = 'button';
    closeButton.textContent = '收起';
    closeButton.setAttribute('aria-label', '收起本课上下文');
    const header = document.createElement('div');
    header.className = 'gy-context-head';
    header.append(title, closeButton);
    const links = document.createElement('nav');
    links.setAttribute('aria-label', '本课相关入口');
    const resource = document.createElement('a');
    resource.textContent = '本课资料';
    resource.href = '/my-ai/library';
    const plan = document.createElement('a');
    plan.textContent = '学习计划';
    plan.href = '/my-ai/plan';
    links.append(resource, plan);
    const information = document.createElement('div');
    information.className = 'gy-context-information';
    const empty = document.createElement('p');
    empty.className = 'gy-context-empty';
    empty.textContent = '暂时没有可展示的教学证据。';
    information.append(empty);
    const content = document.createElement('div');
    content.id = aside.id + '-content';
    content.className = 'gy-context-content';
    content.append(header, information, links);
    aside.classList.add('gy-context-panel');
    aside.setAttribute('aria-labelledby', titleId);
    aside.append(content);
    const dialog = document.createElement('dialog');
    dialog.className = 'gy-context-panel gy-context-dialog';
    dialog.setAttribute('aria-labelledby', titleId);
    aside.after(dialog);
    aside.hidden = true;
    trigger.setAttribute('aria-controls', content.id);
    trigger.setAttribute('aria-expanded', 'false');
    let opened = false;
    const close = (restoreFocus = true) => {
      if (!opened) return;
      opened = false;
      if (dialog.open) dialog.close();
      aside.append(content);
      aside.hidden = true;
      for (const {node, mark} of originals) mark.replaceWith(node);
      trigger.setAttribute('aria-expanded', 'false');
      onToggle(false);
      if (restoreFocus) {
        const target = trigger.getClientRects().length ? trigger : learningToolbar?.toggle;
        target?.focus({preventScroll:true});
      }
    };
    const show = () => {
      learningToolbar?.close();
      opened = true;
      for (const {node, mark} of originals) {
        node.before(mark);
        information.append(node);
      }
      if (small.matches || root.classList.contains('gy-classroom-fullscreen')) {
        dialog.append(content);
        dialog.showModal();
      } else {
        aside.hidden = false;
      }
      trigger.setAttribute('aria-expanded', 'true');
      onToggle(true);
      closeButton.focus({preventScroll:true});
    };
    closeButton.addEventListener('click', () => close());
    trigger.addEventListener('click', () => { if (opened) close(); else show(); });
    dialog.addEventListener('close', () => { if (opened && !dialog.open) close(); });
    small.addEventListener('change', () => { if (opened) close(); });
    aside.addEventListener('keydown', event => { if (event.key === 'Escape') close(); });
    return {
      close,
      update(courseId) {
        resource.href = '/my-ai/library' + (courseId ? '?' + new URLSearchParams({courseId}) : '');
        empty.hidden = originals.some(({node}) => !node.hidden && node.textContent.trim());
      }
    };
  }
  // 仅当焦点在工作区空白处时启用快捷键，保留输入法与其他控件的默认行为。
  document.addEventListener('keydown', event => {
    if (event.key !== '/' || event.defaultPrevented || event.repeat || event.isComposing ||
        event.ctrlKey || event.metaKey || event.altKey || event.shiftKey ||
        event.target.isContentEditable || event.target.closest('input, textarea, select, [role=textbox]') ||
        document.querySelector('dialog[open], :popover-open')) return;
    const field = document.querySelector('#goal, #ask-question, #chat-input');
    if (!field || field.disabled || !field.getClientRects().length) return;
    event.preventDefault();
    field.focus();
  });

  function addSectionIcons(side) {
    const paths = {
      'my-ai': 'M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z',
      chat: 'M8 18l-5 3V7a3 3 0 0 1 3-3h12a3 3 0 0 1 3 3v8a3 3 0 0 1-3 3H8zM7 9h10M7 13h6',
      library: 'M3 4h4v16H3zM10 4h4v16h-4zM17 6l4 13M3 15h4',
      reports: 'M3 3v18h18M8 16v-6m5 6V5m5 11v-4',
      plan: 'M3 6h18v15H3zM7 3v5m10-5v5M3 11h18m-12 5 2 2 4-4',
      preferences: 'M3 7h4m4 0h10M3 17h10m4 0h4M7 5h4v4H7zM13 15h4v4h-4z',
      memories: 'M5 20V4h14v16l-7-5z',
      tasks: 'M9 4h6v4H9zM9 6H5v15h14V6h-4M9 14l2 2 4-5',
      usage: 'M20 14a8 8 0 1 1-10-10v10zM14 3v7h7a8 8 0 0 0-7-7z',
      profile: 'M8 8a4 4 0 1 1 8 0 4 4 0 0 1-8 0M4 21a8 7 0 0 1 16 0',
      settings: 'M9 3h6l1 3 3 1 2 5-2 2v3l-4 4-3-1-3 1-4-4v-3l-2-2 2-5 3-1zM9 12a3 3 0 1 1 6 0 3 3 0 0 1-6 0',
      data: 'M4 6a8 3 0 1 0 16 0 8 3 0 1 0-16 0v12a8 3 0 0 0 16 0V6M4 12a8 3 0 0 0 16 0'
    };
    for (const link of side.querySelectorAll('a')) {
      const d = paths[link.pathname.split('/').pop()];
      if (!d) continue;
      link.insertAdjacentHTML('afterbegin', '<svg width="18" height="18" viewBox="0 0 24 24" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linejoin="round" stroke-linecap="round"><path d="' + d + '"/></svg>');
    }
  }

  // 模板只修改草稿，不发请求。切换模板时保留用户补充的内容。
  function createStarters(input, heading, prompts) {
    const intro = document.createElement('section');
    intro.className = 'gy-starters';
    intro.innerHTML = '<svg aria-hidden="true" width="52" height="44" viewBox="0 0 52 44" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linejoin="round" stroke-linecap="round">' +
      '<path fill="var(--gy-surface-alt)" d="M4 8q11-3 22 4 11-7 22-4v28q-11-3-22 3-11-6-22-3z"/><path d="M26 12v27M11 16l8 2m-8 5 6 1M33 18l8-2m-8 9 5-1"/></svg>';
    const title = document.createElement('h2');
    title.textContent = heading;
    intro.append(title);
    for (const [label, prompt] of prompts) {
      const action = document.createElement('button');
      action.type = 'button';
      action.innerHTML = '<strong></strong><span></span><svg aria-hidden="true" width="18" height="18" viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round"><path d="M4 5h11v11M4 16 15 5"/></svg>';
      action.querySelector('strong').textContent = label;
      action.querySelector('span').textContent = prompt;
      action.addEventListener('click', () => {
        const draft = input.value;
        const previous = prompts.find(([, text]) => draft.startsWith(text));
        input.value = prompt + (previous ? draft.slice(previous[1].length) : draft);
        input.dispatchEvent(new Event('input', {bubbles: true}));
        input.focus();
        input.setSelectionRange(input.value.length, input.value.length);
      });
      intro.append(action);
    }
    return intro;
  }
  window.GangyiWorkspace = {compactToolbar, contextPanel, createStarters};
})();
