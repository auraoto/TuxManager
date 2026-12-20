window.onerror = (msg, url, line) =>
  chrome.webview.postMessage({ action: 'smoke', label: 'error', msg, line });
const wait = (ms) => new Promise((r) => setTimeout(r, ms));
async function snap(label) {
  await wait(550);
  send('smoke', { label });
  await wait(250);
}
async function test() {
  for (let i = 0; i < 80 && !catalog.length; i++) await wait(100);
  if (catalog.length !== 17) throw Error('catalog not ready');
  if (!$('#found').textContent.startsWith('17 ')) throw Error('catalog count');
  await snap('catalog');
  for (const [term, key] of [['ZorinOS', 'zorin'], ['ElementaryOS', 'elementary'], ['Gentoo', 'gentoo'], ['opensuse', 'suse']]) {
    $('#search').value = term;
    $('#search').dispatchEvent(new Event('input', { bubbles: true }));
    if ($('.card')?.dataset.id !== key || document.querySelectorAll('.card').length !== 1)
      throw Error('search ' + term);
  }
  $('#search').value = '';
  $('#search').dispatchEvent(new Event('input', { bubbles: true }));
  $('[data-name="Гибкие"]').click();
  if (!$('[data-id="suse"]') || !$('[data-id="gentoo"]')) throw Error('group');
  $('[data-name="Все"]').click();
  if (!reducedMotion.matches && motionEnabled && !$('.card').getAnimations().length) throw Error('card animation');
  $('[data-a="recommendations"]').click();
  await snap('choices');
  $('[data-a="recommend"][data-id="fed"]').click();
  if (id !== 'fed' || variant().de !== 'KDE Plasma') throw Error('choice');
  $('#search').value = 'Mint';
  $('#search').dispatchEvent(new Event('input', { bubbles: true }));
  if (document.querySelectorAll('.card').length !== 1) throw Error('search');
  $('#search').value = '';
  $('#search').dispatchEvent(new Event('input', { bubbles: true }));
  activity({ event: 'start', action: 'download', cancel: true });
  activity({ event: 'progress', done: 128, total: 512, phase: 'Тест' });
  if ($('progress').value !== 0.25) throw Error('progress');
  activity({ event: 'idle' });
  document.querySelector('[data-id="arch"]').click();
  document.querySelector('#guided').click();
  if (guided) throw Error('arch');
  await snap('arch');
  for (let d of catalog) {
    document.querySelector('[data-id="' + d.id + '"]').click();
    if (d.id === 'suse') {
      if (!reducedMotion.matches && motionEnabled && !$('.waves').getAnimations().length) throw Error('distro animation');
      await snap('suse');
    }
    for (let opt = 0; opt < d.options.length; opt++) {
      let sel = document.querySelector('#environment');
      sel.value = opt;
      sel.dispatchEvent(new Event('change', { bubbles: true }));
      if (variant().url !== d.options[opt].url || variant().de !== d.options[opt].de) throw Error('invalid variant ' + d.id);
      if (!filename().endsWith('.iso') || !$('.meta').textContent.includes(filename()) || !plan()[1][1].includes(filename())) throw Error('filename ' + d.id);
      if ($('.card.selected').dataset.id !== d.id || !docs[d.id]) throw Error('selection ' + d.id);
    }
  }
  if (document.querySelectorAll('.card .logo > :is(img,svg)').length !== catalog.length) throw Error('missing logos');
  await snap('elementary');
  render('guide');
  await snap('guide');
  render('usb');
  activity({event: 'start', action: 'devices'});
  result('devices', [{id: 42, name: 'Test USB', size: 16000000000, tail: '1234'}]);
  activity({event: 'idle'});
  if (!reducedMotion.matches && motionEnabled && !$('.usb .drive').getAnimations().length) throw Error('USB animation');
  $('.drive').click();
  if (!reducedMotion.matches && motionEnabled && !$('.drive.active').getAnimations().length) throw Error('USB selection');
  await snap('usb');
  render('ai');
  await snap('ai');
  $('[data-a="lookup"]').click();
  $('#lookup').value = 'параметры ядра';
  $('[data-a="find"]').click();
  await wait(450);
  if (!$('#results').textContent) throw Error('lookup');
  await snap('lookup');
  modal.close();
  render('settings');
  await snap('settings');
  if ($('#motion').checked) $('#motion').click();
  render('catalog');
  $('[data-id="zorin"]').click();
  if (document.getAnimations().length || motionEnabled) throw Error('reduced motion');
  await snap('zorin');
  render('settings');
  $('#motion').click();
  if (!motionEnabled) throw Error('motion switch');
  render('catalog');
  $('[data-id="gentoo"]').click();
  await snap('gentoo');
  render('files');
  await snap('files');
  send('smoke', { label: 'fixture' });
  await wait(400);
  if (!files || files.type !== 'ext4') throw Error('fixture');
  document.querySelector('[data-a="list"]').click();
  await wait(400);
  await snap('directory');
  document.querySelector('[data-a="preview"]').click();
  await wait(400);
  if (!modal.textContent.includes('Hello ext4!')) throw Error('content');
  modal.close();
  send('smoke', { label: 'compact' });
  render('catalog');
  await snap('narrow');
  send('smoke', { label: 'end' });
}
test().catch((e) =>
  chrome.webview.postMessage({ action: 'smoke', label: 'error', msg: e.message, stack: e.stack }),
);
