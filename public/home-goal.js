/* 首页学习目标。草稿只在本标签页保留，图片由用户确认提交后才上传。 */
(() => {
  'use strict';
  const $ = id => document.getElementById(id);
  const form = $('goal-form'), goal = $('goal'), file = $('goal-image'), mode = $('goal-mode');
  const preview = $('image-preview'), message = $('goal-message'), submit = $('goal-submit');
  const surface = form.querySelector('.home-goal-surface');
  const modes = [...form.querySelectorAll('[data-mode]')];
  const draftKey = 'gy-home-draft';
  const label = [...submit.childNodes];
  let examples = {lite: [], deep: []};
  let imageFile = null, imageUrl = '';

  function showToday() {
    const date = $('home-date');
    if (!date) return;
    const now = new Date();
    date.dateTime = [now.getFullYear(), String(now.getMonth()+1).padStart(2, '0'), String(now.getDate()).padStart(2, '0')].join('-');
    date.textContent = now.toLocaleDateString('zh-CN', {month: 'long', day: 'numeric', weekday: 'long'});
  }
  showToday();
  window.addEventListener('pageshow', showToday);
  document.addEventListener('visibilitychange', () => { if (!document.hidden) showToday(); });
  $('focus-goal')?.addEventListener('click', () => goal.focus());

  function saveDraft() {
    try {
      sessionStorage.setItem(draftKey, JSON.stringify({text: goal.value, mode: mode.value}));
    } catch (_) {}
  }

  function setMode(value) {
    mode.value = value === 'lite' ? 'lite' : 'deep';
    for (const button of modes) {
      button.setAttribute('aria-pressed', String(button.dataset.mode === mode.value));
    }
    renderExamples();
    saveDraft();
  }

  for (const button of modes) {
    button.addEventListener('click', () => setMode(button.dataset.mode));
    button.addEventListener('keydown', event => {
      if (!['ArrowLeft', 'ArrowRight'].includes(event.key)) return;
      event.preventDefault();
      const next = modes.find(item => item !== button);
      next.focus();
      next.click();
    });
  }

  function renderExamples() {
    const target = $('goal-examples');
    target.replaceChildren();
    for (const item of examples[mode.value]) {
      const button = document.createElement('button');
      button.type = 'button';
      button.className = 'goal-example rounded-full border border-sky-100 bg-white/80 px-3 py-2 text-sm font-medium text-sky-900 hover:bg-sky-50';
      button.textContent = item;
      button.disabled = submit.disabled;
      button.addEventListener('click', () => {
        goal.value = item;
        goal.focus();
        saveDraft();
      });
      target.append(button);
    }
  }

  async function loadRecommendations() {
    try {
      const response = await fetch('/api/home/recommendations', {cache:'no-store'});
      if (!response.ok) return;
      const data = await response.json();
      if (['lite','deep'].every(key => Array.isArray(data.items?.[key]) &&
          data.items[key].length && data.items[key].every(item => typeof item === 'string'))) {
        examples = data.items;
        renderExamples();
      }
      if (data.updating || ['pending','running'].includes(data.status)) {
        setTimeout(loadRecommendations, 1000);
      }
    } catch (_) {
      // 推荐是可选内容，离线时不影响输入目标。
    }
  }

  function showMessage(text) {
    message.textContent = text;
    message.classList.toggle('hidden', !text);
  }

  function clearImage() {
    if (imageUrl) URL.revokeObjectURL(imageUrl);
    imageFile = null;
    imageUrl = '';
    file.value = '';
    preview.classList.add('hidden');
    preview.classList.remove('flex');
    showMessage('');
  }

  function pickImage(picked) {
    if (!picked || submit.disabled) return;
    file.value = '';
    if (!picked.type.startsWith('image/')) return showMessage('请选择图片文件。');
    if (picked.size > 5 * 1024 * 1024) return showMessage('图片过大，请选择 5 MB 以内的图片。');
    clearImage();
    imageFile = picked;
    imageUrl = URL.createObjectURL(picked);
    let image = preview.querySelector('img');
    if (!image) {
      image = document.createElement('img');
      image.alt = '参考图片预览';
      preview.prepend(image);
    }
    image.src = imageUrl;
    $('image-name').textContent = picked.name;
    const size = picked.size < 1024 * 1024 ? Math.ceil(picked.size / 1024) + ' KB' :
      (picked.size / 1024 / 1024).toFixed(1) + ' MB';
    $('image-meta').textContent = size + ' · 将结合图片生成学习目标';
    preview.classList.remove('hidden');
    preview.classList.add('flex');
  }

  $('pick-image').title = '也可以向输入框粘贴或拖入图片，最大 5 MB';
  $('pick-image').onclick = () => file.click();
  $('remove-image').onclick = () => { clearImage(); goal.focus(); };
  file.addEventListener('change', () => pickImage(file.files?.[0]));
  goal.addEventListener('paste', event => {
    const image = [...event.clipboardData.files].find(item => item.type.startsWith('image/'));
    if (!image) return;
    event.preventDefault();
    pickImage(image);
  });
  surface.addEventListener('dragover', event => {
    if (!event.dataTransfer.types.includes('Files')) return;
    event.preventDefault();
    surface.classList.toggle('is-dragging', !submit.disabled);
  });
  surface.addEventListener('dragleave', event => {
    if (!surface.contains(event.relatedTarget)) surface.classList.remove('is-dragging');
  });
  surface.addEventListener('drop', event => {
    surface.classList.remove('is-dragging');
    if (!event.dataTransfer.files.length) return;
    event.preventDefault();
    pickImage(event.dataTransfer.files[0]);
  });

  function anonymousId() {
    const create = () => 'anon_' + (window.crypto?.randomUUID?.() ||
      Date.now().toString(36) + '-' + Math.random().toString(36).slice(2));
    try {
      let id = localStorage.getItem('gangyi-anonymous-id');
      if (!id) {
        id = create();
        localStorage.setItem('gangyi-anonymous-id', id);
      }
      return id;
    } catch (_) { return create(); }
  }

  function setBusy(busy) {
    form.setAttribute('aria-busy', String(busy));
    goal.readOnly = busy;
    for (const button of form.querySelectorAll('button')) button.disabled = busy;
    if (busy) submit.textContent = imageFile ? '正在识别图片…' : '正在准备课程…';
    else submit.replaceChildren(...label);
  }

  goal.addEventListener('input', saveDraft);
  goal.addEventListener('keydown', event => {
    if (event.key !== 'Enter' || event.shiftKey || event.isComposing || event.keyCode === 229) return;
    event.preventDefault();
    if (!event.repeat && !submit.disabled) form.requestSubmit();
  });
  window.addEventListener('pageshow', event => { if (event.persisted) setBusy(false); });
  form.addEventListener('submit', async event => {
    event.preventDefault();
    if (submit.disabled) return;
    const text = goal.value.trim();
    if (!text && !imageFile) {
      showMessage('请输入学习目标，或上传一张相关图片。');
      goal.focus();
      return;
    }
    showMessage('');
    setBusy(true);
    let target = text;
    const intent = !imageFile && window.GangyiStudyIntent?.fromHome(text);
    if (imageFile) {
      try {
        const data = new FormData();
        data.append('image', imageFile);
        data.append('prompt', text);
        data.append('mode', mode.value);
        const response = await fetch('/api/analyze-image-goal', {method:'POST', body:data});
        const result = await response.json();
        if (!response.ok || !result.success || !result.goal) throw new Error(result.message);
        target = result.goal;
      } catch (_) {
        setBusy(false);
        showMessage('图片识别未完成。可重试，或移除图片后只用文字生成课程。');
        goal.focus();
        return;
      }
    }
    try { sessionStorage.removeItem(draftKey); } catch (_) {}
    location.assign(intent || '/plan?' + new URLSearchParams({goal:target, mode:mode.value, anonymousId:anonymousId()}));
  });

  let draft;
  try { draft = JSON.parse(sessionStorage.getItem(draftKey)); } catch (_) {}
  if (!goal.value && typeof draft?.text === 'string') goal.value = draft.text;
  setMode(draft?.mode);
  loadRecommendations();
})();
