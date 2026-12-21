'use strict';
const $ = (s) => document.querySelector(s),
  main = $('#main'),
  modal = $('#modal');
const paths = {
  grid: 'M3 3h7v7H3z M14 3h7v7h-7z M3 14h7v7H3z M14 14h7v7h-7z',
  usb: 'M8 8V3h8v5M6 8h12v10a3 3 0 0 1-3 3H9a3 3 0 0 1-3-3z M11 5v1m2-1v1m-2 11h2',
  book: 'M12 6Q8 3 2 5v14q6-2 10 1 4-3 10-1V5q-6-2-10 1v14',
  folder: 'M3 7V5a1 1 0 0 1 1-1h6l2 3h8a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V7zm0 3h18',
  spark: 'M10 3c1 6 2 8 8 9-6 1-7 3-8 9-1-6-2-8-8-9 6-1 7-3 8-9zM19 2v6m-3-3h6m-3 11v5m-2.5-2.5h5',
  settings:
    'M9 4l1-2h4l1 2 2 1 2-.3 2 3.5-1.6 1.8v4l1.6 1.8-2 3.5-2-.3-2 1-1 2h-4l-1-2-2-1-2 .3-2-3.5L4.6 14v-4L3 8.2l2-3.5L7 5z M16 12a4 4 0 1 1-8 0 4 4 0 1 1 8 0',
  down: 'M12 3v12m-5-5 5 5 5-5M4 15v4a1 1 0 0 0 1 1h14a1 1 0 0 0 1-1v-4',
  right: 'M5 12h14m-6-6 6 6-6 6',
  back: 'M19 12H5m6-6-6 6 6 6',
  arrow: 'M6 18 18 6M8 6h10v10',
  close: 'M6 6l12 12M6 18 18 6',
  tick: 'M5 12l5 5L20 6',
  expand: 'M6 9l6 6 6-6',
  search: 'M17 10a7 7 0 1 1-14 0 7 7 0 0 1 14 0zm-2 5 6 6',
  shield: 'M12 2 3 6v5q1 7 9 11 8-4 9-11V6zM8 12l3 3 5-6',
  disc: 'M22 12a10 10 0 1 1-20 0 10 10 0 0 1 20 0ZM15 12a3 3 0 1 1-6 0 3 3 0 0 1 6 0ZM5 12a7 7 0 0 1 7-7',
  refresh: 'M20 10a8 8 0 0 0-14-4L3 9m0-5v5h5m-4 5a8 8 0 0 0 14 4l3-3m0 5v-5h-5',
  file: 'M5 3h9l5 5v13H5z M14 3v6h5 M9 13h6m-6 4h4',
  disk: 'M3 14 6 4h12l3 10v6H3zM3 14h18m-4 3h1m-5 0h1',
  send: 'M12 20V4m-7 7 7-7 7 7',
  lock: 'M5 10h14v11H5zM8 10V7a4 4 0 1 1 8 0v3m-4 4v3',
  info: 'M22 12a10 10 0 1 1-20 0 10 10 0 0 1 20 0ZM12 11v6m0-10v.5',
  cpu: 'M5 5h14v14H5z M9 9h6v6H9z M9 2v3m6-3v3M9 19v3m6-3v3M2 9h3m-3 6h3m14-6h3m-3 6h3',
};
function icon(k, size = 19) {
  return `<svg width="${size}" height="${size}" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round" viewBox="0 0 24 24"><path d="${paths[k]}"/></svg>`;
}
const esc = (s) =>
  String(s ?? '').replace(
    /[<>&"']/g,
    (x) => ({ '<': '&lt;', '>': '&gt;', '&': '&amp;', '"': '&quot;', "'": '&#39;' })[x],
  );
const send = (action, obj = {}) => chrome.webview.postMessage({ ...obj, action });
let english = true;
const tr = (ru, en) => english ? en : ru;
const desktop = (option) => english && option.deEn ? option.deEn : option.de;
const description = (d) => tr(d.desc, d.descEn);
const pagesForLanguage = () => ({
  catalog: ['grid', tr('Каталог', 'Catalog')],
  usb: ['usb', tr('Запись USB', 'Write USB')],
  guide: ['book', tr('Установка', 'Installation')],
  files: ['folder', tr('Файлы Linux', 'Linux files')],
  ai: ['spark', 'Tux Assistant'],
  settings: ['settings', tr('Настройки', 'Settings')],
});
let catalog = [],
  docs = {},
  config = {},
  page = 'catalog',
  id = 'ubu',
  opt = 0,
  guided = true,
  filter = 'Все',
  query = '',
  job = '',
  indexed = [],
  syncing = false,
  thinking = false,
  history = [],
  question = '',
  ready = null,
  devices = null,
  device = -1,
  written = '',
  parts = null,
  files = null,
  folderQuery = '',
  previewTitle = '',
  timeOut,
  checks = {},
  selection = {};
const dist = () => catalog.find((x) => x.id === id),
  variant = () => dist().options[opt],
  selectionData = () => ({ id, opt, guided });
const valid = () => ready && ready.url === variant().url,
  filename = () => variant().filename || variant().url.split('/').pop();
const edition = () => variant().version || dist().version;
const logo = (d) => `<span class="logo" style="--brand:${d.color}">${logos[d.icon]}</span>`;
const button = (act, ic, text, cls = '', attrs = '') =>
  `<button data-a="${act}" class="${cls}" ${attrs}>${ic ? icon(ic) : ''}${text}</button>`;
const link = (url, title) =>
  button('link', '', esc(title) + icon('arrow', 15), 'link', `data-url="${esc(url)}"`);
const note = (s, ic = 'info') => `<div class="note">${icon(ic, 18)}<div>${s}</div></div>`;
const title = (name, desc = '', extra = '') =>
  `<header><div><h1>${name}</h1>${desc ? `<p>${desc}</p>` : ''}</div>${extra}</header>`;
function size(n) {
  if (!n) return tr('0 Б', '0 B');
  let unit = Math.min(Math.floor(Math.log(n) / Math.log(1024)), 4);
  return (
    (n / 1024 ** unit).toLocaleString(tr('ru', 'en'), { maximumFractionDigits: unit < 2 ? 0 : 2 }) +
    ' ' +
    [tr('Б', 'B'), tr('КиБ', 'KiB'), tr('МиБ', 'MiB'), tr('ГиБ', 'GiB'), tr('ТиБ', 'TiB')][unit]
  );
}
const reducedMotion = matchMedia('(prefers-reduced-motion: reduce)');
let motionEnabled = true;
function applyMotion() {
  const off = !motionEnabled || reducedMotion.matches;
  document.documentElement.classList.toggle('still', off);
  if (off) document.getAnimations().forEach((a) => a.cancel());
}
reducedMotion.addEventListener('change', applyMotion);
function reveal(nodes, offset = '0 10px', duration = 240) {
  if (!motionEnabled || reducedMotion.matches) return;
  nodes.forEach((node, i) => {
    node.animate(
      [{ opacity: 0, translate: offset }, { opacity: 1, translate: '0 0' }],
      { duration, delay: Math.min(i * 14, 150), easing: 'cubic-bezier(.22, .72, .24, 1)', fill: 'backwards' },
    );
  });
}
function revealDistro() {
  reveal([$('.detail section')], '10px 0');
  if (!motionEnabled || reducedMotion.matches) return;
  $('.art .logo').animate(
    [{ opacity: 0, transform: 'translateY(12px) scale(.78)' },
     { opacity: 1, transform: 'translateY(-2px) scale(1.05)', offset: .7 },
     { transform: 'none' }],
    { duration: 370, easing: 'ease-out' },
  );
  $('.waves').animate(
    [{ transform: 'translateX(-11%) scale(1.26)', opacity: 0 }, { transform: 'none', opacity: .38 }],
    { duration: 480, easing: 'ease-out' },
  );
}
function toast(s, bad = false) {
  let el = $('#toast');
  clearTimeout(timeOut);
  el.className = bad ? 'bad' : '';
  el.hidden = false;
  el.innerHTML =
    icon(bad ? 'info' : 'tick') + `<span>${esc(s)}</span>` + button('hideToast', 'close', '', 'bare');
  reveal([el], '0 14px', 200);
  timeOut = setTimeout(() => (el.hidden = true), bad ? 11000 : 5000);
}
function showDialog(html) {
  modal.innerHTML = button('dismiss', 'close', '', 'bare x', `aria-label="${tr('Закрыть', 'Close')}"`) + html;
  modal.showModal();
}
function nav() {
  const pages = pagesForLanguage();
  const item = (k) =>
    button(
      'page',
      pages[k][0],
      `<span>${pages[k][1]}</span>` + (k === 'usb' && ready ? '<i></i>' : ''),
      page === k ? 'current' : '',
      `data-page="${k}" title="${pages[k][1]}"`,
    );
  $('#nav').innerHTML =
    `<small>${tr('СИСТЕМА', 'SYSTEM')}</small>${['catalog', 'usb', 'guide', 'files'].map(item).join('')}<small>${tr('ПОМОЩЬ', 'HELP')}</small>${item('ai')}`;
  $('#foot').innerHTML = `<div class="languages" role="group" aria-label="Язык / Language">${['ru', 'en'].map(lang =>
    button('language', '', lang.toUpperCase(), '', `lang="${lang}" title="${lang === 'ru' ? 'Русский' : 'English'}" aria-pressed="${english === (lang === 'en')}"`)).join('')}</div>` + item('settings');
}
function render(to, reset = true) {
  const entering = !main.firstElementChild || (to && to !== page);
  if (to) page = to;
  nav();
  main.className = page;
  main.innerHTML = {
    catalog: catalogPage,
    usb: usbPage,
    guide: guidePage,
    files: filesPage,
    ai: aiPage,
    settings: settingsPage,
  }[page]();
  if (reset) main.scrollTop = 0;
  if (page === 'catalog') {
    drawCards(entering);
    if (entering) revealDistro();
  } else if (entering && page === 'usb') {
    animateUsb();
  } else if (entering) {
    reveal(main.querySelectorAll('.limit > *, .chat > *'));
  }
  if (page === 'files' && files) drawRows();
  if (page === 'ai') scrollChat();
}
function catalogPage() {
  const groups = ['All', 'Beginner', 'Gaming', 'Customizable', 'Specialized'];
  return `<div class="browse">${title(tr('Каталог Linux', 'Linux catalog'), `<span id="found"></span> · x86_64`, button('recommendations', 'spark', tr('Что выбрать?', 'Help me choose'), 'link'))}
 <div class="search">${icon('search')}<input type="search" autocomplete="off" id="search" aria-label="${tr('Найти дистрибутив', 'Find a distribution')}" placeholder="${tr('Поиск дистрибутива', 'Search distributions')}" value="${esc(query)}"><kbd>Ctrl K</kbd></div>
 <div class="tabs">${['Все', 'Для старта', 'Игровые', 'Гибкие', 'Специальные'].map((f, index) => button('filter', '', tr(f, groups[index]), f === filter ? 'chosen' : '', `data-name="${f}"`)).join('')}</div>
 <div id="cards"></div></div><div class="detail" id="detail">${details()}</div>`;
}
const searchKey = (s) => s.toLowerCase().replace(/\s+/g, '');
function drawCards(animate = false) {
  const term = searchKey(query);
  let results = catalog.filter(
    (d) =>
      (filter === 'Все' || filter === d.group) &&
      searchKey([d.name, d.version, description(d), ...d.options.map(desktop)].join(' ')).includes(term),
  );
  $('#found').textContent = results.length === catalog.length ? `${catalog.length} ${tr('дистрибутивов', 'distributions')}` : `${tr('Найдено', 'Found')} ${results.length} ${tr('из', 'of')} ${catalog.length}`;
  $('#cards').innerHTML =
    results
      .map(
        (d) =>
          `<button class="card ${id === d.id ? 'selected' : ''}" data-a="select" data-id="${d.id}" aria-pressed="${id === d.id}">${logo(d)}<div><b>${d.name}</b><span>${esc(d.id === id ? edition() : d.version)}</span></div>${id === d.id ? `<em>${icon('tick', 13)}</em>` : ''}</button>`,
      )
      .join('') ||
    `<div class="empty"><h3>${tr('Ничего не найдено', 'No matches')}</h3>${button('reset', 'refresh', tr('Сбросить фильтры', 'Clear filters'))}</div>`;
  if (animate) reveal(document.querySelectorAll('#cards .card'), '0 12px', 220);
}
function recommendations() {
  const options = [
    ['mint', 0, tr('Привычный рабочий стол', 'A familiar desktop'), tr('Меню приложений, панель и системный лоток в знакомой компоновке.', 'An application menu, taskbar and system tray in familiar places.')],
    [
      'ubu',
      0,
      tr('Простое рабочее пространство', 'A simple workspace'),
      tr('GNOME с обзором окон, поиском приложений и рабочими пространствами.', 'GNOME with an overview of windows, application search and workspaces.'),
    ],
    [
      'fed',
      1,
      tr('Гибкая настройка интерфейса', 'A customizable interface'),
      tr('В KDE Plasma можно менять панели, виджеты и сочетания клавиш.', 'KDE Plasma lets you change panels, widgets and keyboard shortcuts.'),
    ],
    ['mint', 2, tr('Для менее мощного компьютера', 'For less powerful PCs'), tr('Xfce с лёгким оконным менеджером и классическим меню.', 'Xfce with a lightweight window manager and a traditional menu.')],
    ['baz', 0, tr('Игры на ПК', 'PC gaming'), tr('Укажите свою видеокарту в списке вариантов Bazzite перед скачиванием.', 'Select your graphics card in the Bazzite options before downloading.')],
    [
      'arch',
      0,
      tr('Собрать систему вручную', 'Build a system manually'),
      tr('Выберите окружение и способ установки Arch. Для пошагового мастера включите archinstall.', 'Choose a desktop and installation method for Arch. Enable archinstall for a guided setup.'),
    ],
  ];
  showDialog(
    `<h2>${tr('Что вам важно?', 'What matters to you?')}</h2><p>${tr('Выберите задачу, чтобы открыть подходящий вариант. Ничего не скачается автоматически.', 'Choose a goal to see a suggested distribution. Downloads only start when you request them.')}</p><div class="picks">` +
      options
        .map(([key, i, t, s]) => {
          const d = catalog.find((x) => x.id === key);
          return button(
            'recommend',
            '',
            logo(d) +
              '<div><b>' +
              t +
              '</b><p>' +
              d.name +
              ' · ' +
              desktop(d.options[i]) +
              '</p><p class="hint">' +
              s +
              '</p></div>' +
              icon('right'),
            'pick',
            'data-id="' + key + '" data-i="' + i + '"',
          );
        })
        .join('') +
      '</div>',
  );
}
function details() {
  const d = dist(),
    v = variant(),
    shared = d.options.every((o) => o.url === v.url);
  const hint = {
    artix: tr('Графические образы включают Calamares. Base предназначен для ручной установки.', 'Desktop images include Calamares. Choose Base for a manual installation.'),
    arch: tr('Официальный ISO содержит archinstall. Переключатель меняет шаги в плане установки.', 'The official ISO includes archinstall. This switch changes the steps in your plan.'),
    baz: tr('Выберите окружение и серию видеокарты.', 'Select a desktop and graphics card series.'),
    suse: tr('Образ зависит от типа установки. Выберите тот же рабочий стол в Agama.', 'The installer type determines the image. Select the same desktop in Agama.'),
    gentoo: tr('Это среда для ручной установки. Рабочий стол новой системы настраивается отдельно.', 'This is a manual installation environment. Configure your installed desktop separately.'),
    elementary: tr('Pantheon входит в официальный образ. Ссылку на ISO приложение получит перед загрузкой.', 'The official image includes Pantheon. The app will request a fresh link before downloading.'),
  }[id] || (shared ? tr('Один ISO для всех вариантов. Повторите выбор в установщике.', 'All options share one ISO. Select your desktop again in the installer.') : tr('Для этого варианта будет загружен отдельный ISO.', 'This option has its own ISO image.'));
  const label = { artix: tr('Окружение и система инициализации', 'Desktop and init system'), suse: tr('Окружение и установщик', 'Desktop and installer'), gentoo: tr('Среда установки', 'Installation environment'), zorin: tr('Редакция и окружение', 'Edition and desktop') }[id] || tr('Окружение рабочего стола', 'Desktop environment');
  return `<div class="art" style="--brand:${d.color}"><svg class="waves" width="100%" height="100%" viewBox="0 0 320 144" preserveAspectRatio="none">${Array.from({ length: 20 }, (_, i) => `<path d="M-20 ${90 + i * 5} Q60 ${i * 5 - 15} 145 ${70 + i * 5} T345 ${i * 4 + 10}"/>`).join('')}</svg>${logo(d)}</div>
 <section><div class="between"><h2>${d.name}</h2><span class="badge">${esc(edition())}</span></div><p>${description(d)}</p>
 <label for="environment">${label}</label>
 <div class="select"><select id="environment" ${d.options.length === 1 ? 'disabled' : ''}>${d.options.map((x, i) => `<option value="${i}" ${i === opt ? 'selected' : ''}>${esc(desktop(x))}</option>`).join('')}</select>${icon('expand', 16)}</div>
 ${id === 'arch' ? `<label class="toggle"><input type="checkbox" id="guided" ${guided ? 'checked' : ''}><span></span>${tr('Использовать archinstall', 'Use archinstall')}</label>` : ''}
 <p class="hint">${hint}</p>
 <div id="isoControls">${isoControls()}</div>
 </section>`;
}
function isoControls() {
  const d = dist(), v = variant();
  return `<div class="meta"><div>${icon('disc', 17)}<span>${esc(filename())}</span></div>
 <div>${icon('shield', 17)}${link(d.home, new URL(v.url).hostname)}</div>
 ${button('latest', 'refresh', tr('Проверить выпуск', 'Check for updates'), 'bare latest')}</div>
 ${valid() ? `<div class="ok">${icon('tick', 16)} ${tr('ISO проверен ·', 'ISO verified ·')} ${size(ready.size)}</div>${button('toUsb', 'usb', tr('Записать на USB', 'Write to USB'), 'primary wide')}` : button('download', 'down', tr('Скачать ISO', 'Download ISO'), 'primary wide', 'data-task')}
 <div class="row companions">${button(valid() ? 'download' : 'local', valid() ? 'down' : 'folder', valid() ? tr('Скачать снова', 'Download again') : tr('Открыть ISO', 'Open ISO'), 'bare', 'data-task')}${button('page', 'book', tr('Инструкция', 'Instructions'), 'bare', 'data-page="guide"')}</div>`;
}
function mini() {
  return `<div class="mini">${logo(dist())}<div><b>${dist().name} · ${esc(edition())}</b><p>${esc(desktop(variant()))}${id === 'arch' ? (guided ? ' · archinstall' : tr(' · Вручную', ' · Manual')) : ''}</p></div>${button('page', '', tr('Изменить', 'Change'), 'link', 'data-page="catalog"')}</div>`;
}
function animateUsb() {
  reveal(main.querySelectorAll('.limit > *'), '0 18px', 360);
  reveal(main.querySelectorAll('.drive'), '16px 0', 310);
  if (motionEnabled && !reducedMotion.matches)
    $('.usb .filename svg').animate(
      [{ transform: 'rotate(-115deg) scale(.7)' }, { transform: 'none' }],
      { duration: 630, easing: 'ease-out' },
    );
}
function usbPage() {
  const good = valid(),
    usb = devices?.[device];
  return `<div class="limit">${title(tr('Запись USB', 'Write USB'), tr('Создание загрузочной флешки из проверенного ISO', 'Create a bootable USB drive from a verified ISO'))}${mini()}
 <section class="box"><h3>${tr('1. Образ системы', '1. System image')}</h3><div class="filename">${icon('disc', 25)}<div>${esc(good ? ready.path : filename())}${good ? `<p class="ok">SHA-${ready.hash.length * 4} ${tr('совпадает ·', 'matches ·')} ${size(ready.size)}</p>` : ''}</div></div>
 ${!good ? `<div class="row">${button('download', 'down', tr('Скачать ISO', 'Download ISO'), 'primary')}${button('local', 'folder', tr('Выбрать ISO', 'Choose ISO'))}</div><p class="hint">${tr('Откройте официальный образ выбранной версии и окружения.', 'Open the official image for the selected release and desktop.')}</p>` : `<details><summary>${tr('Контрольная сумма', 'Checksum')}</summary><code>${ready.hash}</code></details>`}</section>
 <section class="box"><div class="between"><h3>${tr('2. Съёмный USB-накопитель', '2. Removable USB drive')}</h3>${button('devices', 'refresh', tr('Обновить', 'Refresh'), 'bare')}</div>
 ${devices?.length ? devices.map((d, i) => button('device', 'usb', `${tr('Диск №', 'Disk #')}${d.id} · ${esc(d.name)} · ${size(d.size)} · …${esc(d.tail)}` + (i === device ? icon('tick') : ''), 'drive ' + (i === device ? 'active' : ''), `data-i="${i}"`)).join('') : `<p>${devices === null ? tr('Обновите список устройств.', 'Refresh the device list.') : tr('Флешки не найдены. Подключите съёмный USB-накопитель и обновите список.', 'No flash drives found. Connect a removable USB drive and refresh the list.')}</p>`}
 <p class="hint">${tr('Показаны только USB-устройства, которые Windows определяет как съёмные. Внешние диски с признаком Fixed скрыты.', 'Only USB devices Windows identifies as removable are shown. External drives marked as fixed are hidden.')}</p>
 ${
   usb && good
     ? `<div class="warning">${icon('info')}${tr('Все данные на диске №', 'All data on disk #')}${usb.id} ${tr('будут потеряны. Скопируйте нужные файлы заранее.', 'will be lost. Back up important files first.')}</div>
 ${usb.size < ready.size ? `<p>${tr('Недостаточно места для этого образа.', 'This drive is too small for the image.')}</p>` : `<label for="confirm">${tr('Для подтверждения введите USB', 'To confirm, type USB')} ${usb.id}</label><input id="confirm" autocomplete="off" placeholder="USB ${usb.id}">`}`
     : ''
 }
 ${button('flash', 'usb', tr('Записать и проверить', 'Write and verify'), 'wide danger', 'disabled id="flash"')}</section>
 ${written === variant().url ? `<div class="box"><h3 class="ok">${tr('Запись проверена', 'Write verified')}</h3><p>${tr('Если Windows предложит отформатировать USB, откажитесь. Безопасно извлеките флешку.', 'If Windows asks to format the USB drive, decline. Safely eject the drive.')}</p>${button('page', 'book', tr('Открыть план установки', 'Open installation plan'), 'primary', 'data-page="guide"')}</div>` : ''}</div>`;
}
function plan() {
  let d = dist(),
    de = desktop(variant());
  let install = tr(d.guide, d.guideEn);
  if (id === 'artix' && de.startsWith('Base'))
    install = tr('В образе Base нет графического установщика. Откройте руководство Artix по ручной установке. Настройте сеть и используйте пакеты и службы выбранной системы инициализации.', 'Base has no graphical installer. Follow the Artix manual installation guide. Set up networking and use the packages and services for your selected init system.');
  if (id === 'arch')
    install += guided
      ? ` ${tr('Запустите archinstall. Проверьте разделы, загрузчик, сеть и создание обычного пользователя.', 'Run archinstall. Check partitions, bootloader, networking and the regular user account.')} ${de === tr('Без графики', 'No desktop') ? tr('Выберите минимальный профиль.', 'Choose the minimal profile.') : tr('В Profile → Desktop укажите ', 'Under Profile → Desktop select ') + de + '.'} ${tr('Просмотрите сводку до Install.', 'Review the summary before choosing Install.')}`
      : tr(' Откройте руководство ArchWiki. Подготовьте точки монтирования, базовую систему, fstab и chroot. Настройте сеть, пользователей, ядро и загрузчик. Установите выбранное окружение вручную.', ' Open the ArchWiki installation guide. Prepare mount points, the base system, fstab and chroot. Configure networking, users, the kernel and bootloader. Install the selected desktop manually.');
  return [
    [
      tr('Подготовка', 'Preparation'),
      tr('Сделайте резервную копию важных файлов. Если в Windows включено шифрование, сохраните ключ восстановления BitLocker отдельно. При установке рядом с Windows заранее освободите нераспределённое место через «Управление дисками».', 'Back up important files. If Windows uses encryption, keep a separate copy of your BitLocker recovery key. For dual boot, leave unallocated space in Windows Disk Management before starting.'),
    ],
    [
      tr('Загрузочный носитель', 'Installation media'),
      `${tr('Выбор:', 'Selection:')} ${d.name} ${edition()} · ${de}${tr('. Скачайте', '. Download')} ${filename()} ${tr('и запишите проверенный образ на отдельную флешку. Если Windows предложит форматирование, откажитесь.', 'and write the verified image to a separate USB drive. If Windows asks to format it, decline.')}`,
    ],
    [
      tr('Запуск с USB', 'Boot from USB'),
      tr('Подключите флешку и перезагрузите компьютер. Откройте Boot Menu (часто F12, F11, Esc или F9). Выберите UEFI-запись флешки. Если загрузка заблокирована, проверьте поддержку Secure Boot в документации системы.', 'Connect the USB drive and restart. Open the boot menu (often F12, F11, Esc or F9). Select the UEFI entry for the USB drive. If booting is blocked, check Secure Boot support in the project documentation.'),
    ],
    [tr('Установка ', 'Install ') + d.name, install],
    [
      tr('Проверка разметки', 'Check partitioning'),
      tr('Сверьте модель и размер целевого диска. Для двойной загрузки выберите установку рядом с Windows или используйте свободное место. Не форматируйте раздел Windows и существующий EFI-раздел. При сомнениях остановитесь до подтверждения изменений.', 'Check the target drive model and capacity. For dual boot, choose installation alongside Windows or use free space. Do not format the Windows partition or the existing EFI partition. If unsure, stop before confirming changes.'),
    ],
    [
      tr('Первый запуск', 'First boot'),
      tr('Дождитесь окончания установки, перезагрузитесь и извлеките USB по приглашению. Проверьте сеть, звук и обновления. При двойной загрузке проверьте также доступность Windows.', 'Wait for installation to finish. Restart and remove the USB drive when prompted. Test networking, sound and updates. For dual boot, check that Windows still starts.'),
    ],
  ];
}
function guidePage() {
  let list = plan();
  return `<div class="limit">${title(tr('План установки', 'Installation plan'), tr('Сохраните инструкцию перед перезагрузкой', 'Save these instructions before restarting'), button('export', 'down', tr('Сохранить TXT', 'Save TXT')))}${mini()}<div class="row links">${link(docs[id], tr('Документация', 'Documentation'))}${link(dist().home, tr('Сайт проекта', 'Project website'))}${id === 'arch' ? link(archWiki, 'ArchWiki') : id === 'artix' ? link(artixWiki, 'Artix Wiki') : ''}</div>
 <div class="steps">${list.map(([name, body], i) => `<label class="step"><input type="checkbox" data-step="${i}" ${checks[i] ? 'checked' : ''}><div><b>${i + 1}. ${name}</b><p>${esc(body)}</p></div></label>`).join('')}</div>
 ${button('page', 'spark', tr('Задать вопрос Tux Assistant', 'Ask Tux Assistant'), 'primary', 'data-page="ai"')}</div>`;
}
function filesPage() {
  return `<div class="limit">${title(tr('Файлы Linux', 'Linux files'), tr('Разделы ext2, ext3, ext4 и Btrfs в Windows', 'Access ext2, ext3, ext4 and Btrfs partitions in Windows'), `<span class="badge ok">${icon('lock', 14)}${tr('Только чтение', 'Read only')}</span>`)}
 ${
   files
     ? `<div class="row">${button('up', 'back', tr('Вверх', 'Up'), '', files.path.length ? '' : 'disabled')}<div class="crumb">${esc(files.label || files.type)} / ${files.path.map(esc).join(' / ')}</div>${button('closeFiles', 'close', tr('Закрыть', 'Close'), 'bare')}</div>
 <div class="search">${icon('search')}<input id="folderQuery" type="search" placeholder="${tr('Поиск в текущей папке', 'Search this folder')}" value="${esc(folderQuery)}"></div>
 <div id="rows"></div>`
     : `<div class="sources"><button data-a="scan">${icon('disk', 30)}<h3>${tr('Раздел на диске', 'Disk partition')}</h3><p>${tr('Найти разделы Linux на ПК. Windows запросит права администратора.', 'Find Linux partitions on this PC. Windows will request administrator privileges.')}</p><span>${tr('Найти разделы', 'Find partitions')} ${icon('right', 17)}</span></button>
 <button data-a="image">${icon('file', 30)}<h3>${tr('Образ раздела', 'Partition image')}</h3><p>${tr('Открыть файл .img с одной файловой системой без монтирования.', 'Open an .img file containing one file system without mounting it.')}</p><span>${tr('Выбрать файл', 'Choose file')} ${icon('right', 17)}</span></button></div>
 ${parts ? `<div class="box"><h3>${tr('Найдено разделов ·', 'Partitions found ·')} ${parts.length}</h3>${parts.map((p, i) => button('mount', 'disk', `${tr('Диск №', 'Disk #')}${p.disk} ${tr('· Раздел', '· Partition')} ${p.part} · ${esc(p.label)} · ${p.type} · ${size(p.size)}` + icon('right'), 'drive', `data-i="${i}"`)).join('') || `<p>${tr('Поддерживаемые разделы не обнаружены. Проверьте, что Linux полностью выключен и раздел не зашифрован.', 'No supported partitions found. Check that Linux has fully shut down and the partition is not encrypted.')}</p>`}${parts.length ? button('closeFiles', 'close', tr('Закрыть сеанс', 'End session'), 'bare') : ''}</div>` : ''}
 ${note(tr('Открывайте только доверенные диски после штатного завершения работы Linux. Можно посмотреть текст или скопировать отдельные файлы в Windows. Для Btrfs поддерживается один диск с CRC32C и профилями SINGLE или DUP. LUKS, LVM, RAID, ссылки и разделы с незавершённым журналом не поддерживаются.', 'Only open trusted drives after a clean Linux shutdown. You can preview text or copy individual files to Windows. Btrfs support covers single-device volumes with CRC32C and SINGLE or DUP profiles. LUKS, LVM, RAID, links and partitions with pending journal entries are unsupported.'), 'shield')}`
 }
 </div>`;
}
function drawRows() {
  let rows = files.rows
    .map((r, i) => [...r, i])
    .filter(([n]) => n.toLowerCase().includes(folderQuery.toLowerCase()));
  $('#rows').innerHTML =
    `<div class="between"><p>${tr('Объектов ·', 'Items ·')} ${rows.length}</p><p>${tr('Предпросмотр текста до 64 КиБ', 'Text previews up to 64 KiB')}</p></div>` +
    rows
      .slice(0, 1000)
      .map(
        ([name, type, n, i]) =>
          `<div class="frow"><button data-a="${type === 'dir' ? 'list' : 'preview'}" data-i="${i}" class="bare" ${type === 'other' ? 'disabled' : ''}>${icon(type === 'dir' ? 'folder' : 'file')}<span>${esc(name)}</span></button><span>${type === 'file' ? size(n) : type === 'dir' ? tr('Папка', 'Folder') : tr('Ссылка / спец.', 'Link / special')}</span>${type === 'file' ? button('save', 'down', tr('Сохранить', 'Save'), 'bare', `data-i="${i}"`) : ''}</div>`,
      )
      .join('') +
    (rows.length > 1000 ? `<p>${tr('Показана первая тысяча. Уточните поиск.', 'Showing the first 1,000 items. Refine your search.')}</p>` : '');
}
function excerpts(items) {
  return (
    items
      .map(
        (x) =>
          '<article class="excerpt">' +
          link(x.source, new URL(x.source).hostname) +
          '<p>' +
          esc(x.text.trim().replace(/\n{3,}/g, '\n\n')) +
          '</p></article>',
      )
      .join('') ||
    `<p>${tr('Совпадений пока нет. Попробуйте другой запрос, например UEFI или partition. Проверьте статус индексации в настройках.', 'No matches yet. Try another query, such as UEFI or partition. Check indexing in Settings.')}</p>`
  );
}
function lookup() {
  showDialog(
    `<h2>${tr('Поиск в документации', 'Search documentation')}</h2><p>` +
      dist().name +
      ` ${tr('и ядро Linux · поиск по локальному индексу без API', 'and the Linux kernel · search the local index without an API')}</p><div class="row find"><input maxlength="240" id="lookup" autocomplete="off" placeholder="${tr('Например, разделы или Secure Boot', 'Try partitions or Secure Boot')}">` +
      button('find', 'search', tr('Найти', 'Search'), 'primary') +
      '</div><div id="results"></div>',
  );
  $('#lookup').focus();
}
function formatAnswer(raw) {
  return String(raw)
    .split('\x60\x60\x60')
    .map((block, index) => {
      if (index % 2) return '<pre>' + esc(block.replace(/^[a-z0-9_+-]*\r?\n/i, '').trimEnd()) + '</pre>';
      return esc(block)
        .replace(/\x60([^\x60\n]+)\x60/g, '<code>$1</code>')
        .replace(/\x2a\x2a([^*\n]+)\x2a\x2a/g, '<strong>$1</strong>')
        .replace(/^#{1,4} (.+)$/gm, '<strong>$1</strong>');
    })
    .join('');
}
function aiPage() {
  const samples = [
    tr('Как установить рядом с Windows?', 'How do I install alongside Windows?'),
    tr('Что проверить перед разметкой диска?', 'What should I check before partitioning?'),
    tr('Как выбрать окружение?', 'How do I choose a desktop?'),
  ];
  return `<div class="chat">${title('Tux Assistant', config.model ? esc(config.model) : tr('Помощник по установке Linux', 'Linux installation assistant'), `<div class="row">${button('lookup', 'book', tr('Документация', 'Documentation'))}${button('clear', 'refresh', tr('Новый чат', 'New chat'), 'bare', thinking ? 'disabled' : '')}</div>`)}
 ${mini()}<div id="messages">
 ${
   history.length
     ? ''
     : `<div class="greeting"><div class="tux">${$('.brand .tux').innerHTML}</div><h2>${tr('Чем помочь с', 'How can I help with')} ${dist().name}?</h2>
 <p>${tr('Учитываю выбранное окружение и ищу по документации дистрибутива и ядра Linux. Команды на ПК не выполняю.', 'I use your desktop choice and search the distribution and Linux kernel documentation. I cannot run commands on your PC.')}</p>
 ${config.model ? samples.map((s, i) => button('sample', '', s, 'sample')).join('') : `${button('page', 'settings', tr('Подключить модель', 'Connect a model'), 'primary', 'data-page="settings"')}<p class="hint">${tr('Нужен API с поддержкой Chat Completions.', 'Requires an API that supports Chat Completions.')}</p>`}</div>`
 }
 ${history.map((m, i) => `<div class="msg ${m.role}"><b>${m.role === 'user' ? tr('Вы', 'You') : 'Tux Assistant'}</b><div>${m.role === 'assistant' ? formatAnswer(m.text) : esc(m.text)}</div>${m.sources?.length ? `<div class="links">${button('passages', 'book', tr('Выдержки', 'Excerpts'), 'bare', 'data-i="' + i + '"')} ${m.sources.map((u) => link(u, new URL(u).hostname)).join('')}</div>` : ''}</div>`).join('')}
 ${thinking ? `<p class="ok" role="status">${tr('Tux Assistant готовит ответ', 'Tux Assistant is preparing a reply')}<span class="typing" aria-hidden="true"><i></i><i></i><i></i></span></p>` : ''}</div>
 ${config.model && !indexed.includes(id) ? `<p class="hint">${tr('Руководство выбранной системы пока недоступно. Использую встроенный план и доступные материалы ядра.', 'This distribution guide is currently unavailable. I will use the built-in plan and available kernel documentation.')}</p>` : ''}<div class="composer"><textarea id="question" placeholder="${tr('Спросите об установке…', 'Ask about installation…')}" rows="2" maxlength="4000" ${!config.model || thinking ? 'disabled' : ''}>${esc(question)}</textarea>${button('ask', 'send', '', 'primary', `aria-label="${tr('Отправить', 'Send')}" ${!config.model || thinking ? 'disabled' : ''}`)}</div>
 <p class="hint">${tr('Провайдеру отправляются вопрос, контекст установки, недавние сообщения и выдержки. Не отправляйте секреты. Проверяйте советы перед изменением дисков.', 'Your provider receives the question, installation context, recent messages and excerpts. Keep secrets private. Verify advice before modifying drives.')}</p></div>`;
}
function scrollChat() {
  let m = $('#messages');
  if (m && history.length) m.scrollTop = m.scrollHeight;
}
function settingsPage() {
  return `<div class="limit">${title(tr('Настройки', 'Settings'), 'Tux Manager 1.1 · Windows x64')}
 <section class="box"><h3>${tr('Интерфейс', 'Interface')}</h3>
 <label class="toggle"><input type="checkbox" id="motion" ${motionEnabled ? 'checked' : ''}><span></span>${tr('Анимации интерфейса', 'Interface animations')}</label>
 <p class="hint">${tr('Плавные переходы и эффекты при выборе системы. Если в Windows анимация отключена, приложение учтёт эту настройку.', 'Smooth transitions and effects when choosing a system. Windows settings can also disable animations.')}</p></section>
 <section class="box"><h3>Tux Assistant</h3><p>${tr('Подключите OpenAI-совместимый API. Программа добавит', 'Connect an OpenAI-compatible API. The app appends')} <code>/chat/completions</code> ${tr('к Base URL.', 'to the Base URL.')}</p>
 <label for="base">Base URL</label><input id="base" type="url" autocomplete="off" placeholder="https://api.example.com/v1" value="${esc(config.base)}">
 <label for="model">${tr('Модель', 'Model')}</label><input id="model" placeholder="${tr('Идентификатор модели у провайдера', 'Model ID from your provider')}" value="${esc(config.model)}">
 <label for="key">${tr('Ключ API', 'API key')}</label><input id="key" type="password" autocomplete="new-password" placeholder="${config.keySaved ? tr('Сохранён · оставьте пустым, чтобы не менять', 'Saved · leave blank to keep') : tr('Необязателен для локального сервера', 'Optional for local servers')}">
 <p class="hint">${tr('Ключ защищён Windows DPAPI. При смене Base URL введите ключ заново. HTTP разрешён только для localhost и loopback.', 'Windows DPAPI protects your key. Enter it again if you change the Base URL. HTTP is allowed only for localhost and loopback addresses.')}</p>
 <div class="row">${button('config', 'tick', tr('Сохранить', 'Save'), 'primary')}${config.model ? button('forget', 'close', tr('Удалить настройки', 'Remove settings'), 'bare') : ''}</div></section>
 <section class="box"><div class="between"><h3>${tr('База документации', 'Documentation library')}</h3>${button('sync', 'refresh', tr('Обновить', 'Refresh'), 'bare')}</div>
 <p>${tr('При запуске Tux Manager загружает руководства и каждые 7 дней обновляет локальный индекс. Подходящие фрагменты добавляются к вопросу. Веса модели не меняются.', 'Tux Manager downloads guides at startup and updates the local index every seven days. Relevant passages accompany your question. Model weights stay unchanged.')}</p><div id="doclist">${doclist()}</div></section></div>`;
}
function doclist() {
  return (
    (syncing ? `<p class="ok">${tr('Индексация…', 'Indexing…')}</p>` : '') +
    Object.entries(docs)
      .map(
        ([k, url]) =>
          `<div class="between source">${link(url, catalog.find((d) => d.id === k)?.name || { kernel: tr('Ядро · параметры', 'Kernel · parameters'), kernel2: tr('Ядро · initrd', 'Kernel · initrd') }[k] || k)}${indexed.includes(k) ? icon('tick', 16) : '—'}</div>`,
      )
      .join('')
  );
}
function rememberPlan() {
  send('plan', { ...selectionData(), checks, de: variant().de, version: edition() });
}
function updateOption(changedDistro = true) {
  selection[id] = opt;
  checks = {};
  history = [];
  question = '';
  rememberPlan();
  if (changedDistro) {
    $('#detail').innerHTML = details();
    $('#detail').scrollTop = 0;
    revealDistro();
  } else {
    // Keep focus on the select and preserve the illustration while updating the ISO.
    $('#detail .badge').textContent = edition();
    $('#isoControls').innerHTML = isoControls();
    reveal([$('.meta')], '0 5px', 155);
  }
  for (const card of document.querySelectorAll('.card[data-id]')) {
    const active = card.dataset.id === id;
    if (!active && !card.classList.contains('selected')) continue;
    card.classList.toggle('selected', active);
    if (active && !card.querySelector('em'))
      card.insertAdjacentHTML('beforeend', `<em>${icon('tick', 13)}</em>`);
    if (!active) card.querySelector('em')?.remove();
    card.setAttribute('aria-pressed', active);
    card.querySelector(':scope > div > span').textContent = active ? edition() : catalog.find((d) => d.id === card.dataset.id).version;
  }
}
function submit() {
  if (!question.trim() || thinking || !config.model) return;
  const text = question.trim();
  send('ask', {
    ...selectionData(),
    text,
    history: history.slice(-6).map(({ role, text }) => ({ role, text: text.slice(0, 6000) })),
  });
  history.push({ role: 'user', text });
  question = '';
  thinking = true;
  render();
}
function go(to) {
  if (to === 'usb' && !job) {
    devices = null;
    device = -1;
    send('devices');
  }
  render(to);
}
function downloadPlan() {
  const text =
    `Tux Manager — ${dist().name} ${edition()}\r\n${desktop(variant())}\r\n\r\n` +
    plan()
      .map(([h, p], i) => `${checks[i] ? '[x]' : '[ ]'} ${i + 1}. ${h}\r\n${p}`)
      .join('\r\n\r\n') +
    `\r\n\r\n${docs[id]}\r\n${dist().home}\r\n` +
    (id === 'arch' ? archWiki + '\r\n' : id === 'artix' ? artixWiki + '\r\n' : '');
  send('export', { text });
}
document.addEventListener('click', (event) => {
  let b = event.target.closest('button[data-a]');
  if (!b || b.disabled) return;
  let { a, i } = b.dataset;
  switch (a) {
    case 'language': {
      if (english === (b.lang === 'en')) break;
      const fields = ['base', 'model', 'key'].filter(k => $('#' + k)).map(k => [k, $('#' + k).value]);
      english = b.lang === 'en';
      document.documentElement.lang = b.lang;
      send('language', { english });
      $('#toast').hidden = true;
      render(null, false);
      for (const [k, value] of fields) $('#' + k).value = value;
      break;
    }
    case 'page':
      go(b.dataset.page);
      break;
    case 'toUsb':
      go('usb');
      break;
    case 'recommendations':
      recommendations();
      break;
    case 'recommend':
      modal.close();
      if (thinking) return toast(tr('Дождитесь ответа Tux Assistant', 'Wait for Tux Assistant to reply'), true);
      id = b.dataset.id;
      opt = Number(i);
      filter = 'Все';
      query = '';
      render();
      updateOption();
      document.querySelector('.card.selected').scrollIntoView({ block: 'nearest' });
      break;
    case 'select':
      if (id === b.dataset.id) return;
      if (thinking) return toast(tr('Дождитесь ответа Tux Assistant', 'Wait for Tux Assistant to reply'), true);
      id = b.dataset.id;
      opt = selection[id] ?? 0;
      updateOption();
      break;
    case 'filter':
      if (filter === b.dataset.name) break;
      filter = b.dataset.name;
      $('.tabs .chosen').classList.remove('chosen');
      b.classList.add('chosen');
      drawCards(true);
      break;
    case 'reset':
      filter = 'Все';
      query = '';
      render();
      break;
    case 'link':
      send('link', { url: b.dataset.url });
      break;
    case 'latest':
    case 'download':
    case 'local':
      send(a, selectionData());
      break;
    case 'device':
      device = Number(i);
      render(null, false);
      reveal(main.querySelectorAll('.drive.active, .warning, label[for="confirm"], #confirm'), '0 8px', 260);
      break;
    case 'cancel':
      b.disabled = true;
      b.textContent = tr('Отмена…', 'Cancelling…');
      send('cancel');
      break;
    case 'devices':
    case 'sync':
    case 'image':
    case 'scan':
      send(a);
      break;
    case 'flash': {
      let d = devices[device];
      send('flash', { ...selectionData(), disk: d.id, token: d.token, confirm: $('#confirm').value });
      break;
    }
    case 'export':
      downloadPlan();
      break;
    case 'dismiss':
      modal.close();
      break;
    case 'hideToast':
      $('#toast').hidden = true;
      break;
    case 'closeFiles':
      files = null;
      parts = null;
      send('closeFiles');
      render();
      break;
    case 'up':
      send('list', { row: -1 });
      break;
    case 'mount':
    case 'list':
      send(a, { row: Number(i) });
      break;
    case 'preview':
    case 'save':
      previewTitle = files.rows[i][0];
      send(a, { row: Number(i), name: previewTitle });
      break;
    case 'config':
      send(a, {
        base: $('#base').value.trim(),
        model: $('#model').value.trim(),
        key: $('#key').value.trim(),
      });
      break;
    case 'forget':
      send(a);
      break;
    case 'sample':
      question = b.textContent;
      $('#question').value = question;
      $('#question').focus();
      break;
    case 'lookup':
      lookup();
      break;
    case 'find':
      if ($('#lookup').value.trim()) send('lookup', { id, text: $('#lookup').value.trim() });
      break;
    case 'passages':
      showDialog(`<h2>${tr('Материалы к ответу', 'Reference material')}</h2>` + excerpts(history[i].passages));
      break;
    case 'ask':
      submit();
      break;
    case 'clear':
      history = [];
      question = '';
      render();
      break;
  }
});
document.addEventListener('change', (e) => {
  let t = e.target;
  if (t.id === 'motion') {
    motionEnabled = t.checked;
    applyMotion();
    send('motion', { enabled: motionEnabled });
  }
  if (t.id === 'environment' || t.id === 'guided') {
    if (thinking) {
      $('#detail').innerHTML = details();
      return toast(tr('Дождитесь ответа Tux Assistant', 'Wait for Tux Assistant to reply'), true);
    }
    if (t.id === 'environment') opt = Number(t.value);
    else guided = t.checked;
    updateOption(false);
  }
  if (t.dataset.step !== undefined) {
    checks[t.dataset.step] = t.checked;
    rememberPlan();
  }
});
document.addEventListener('input', (e) => {
  let t = e.target;
  if (t.id === 'search') {
    query = t.value;
    drawCards();
  }
  if (t.id === 'question') question = t.value;
  if (t.id === 'folderQuery') {
    folderQuery = t.value;
    drawRows();
  }
  if (t.id === 'confirm') $('#flash').disabled = t.value !== 'USB ' + devices[device].id;
});
document.addEventListener('keydown', (e) => {
  if (job) return;
  if (e.ctrlKey && e.code === 'KeyK' && $('#search')) {
    e.preventDefault();
    $('#search').focus();
  }
  if (e.target.id === 'lookup' && e.key === 'Enter') {
    e.preventDefault();
    $('[data-a="find"]').click();
  }
  if (e.target.id === 'question' && e.key === 'Enter' && !e.shiftKey && !e.isComposing) {
    e.preventDefault();
    submit();
  }
});
function result(a, data) {
  switch (a) {
    case 'latest': {
      const d = catalog.find((x) => x.id === data.id),
        o = d.options[data.index],
        old = o.url;
      for (const v of d.options) if (v.url === old) Object.assign(v, { ...data.option, de: v.de, deEn: v.deEn });
      if (data.changed) {
        checks = {};
        rememberPlan();
      }
      if (ready && ready.url === old && ready.hash !== data.option.hash) {
        ready = null;
        written = '';
      }
      if (id === data.id && page === 'catalog') {
        $('#detail').innerHTML = details();
        drawCards();
      }
      toast(
        data.changed
          ? tr('Доступен новый образ · ', 'New image available · ') + data.option.version
          : tr('Выпуск проверен · ', 'Release checked · ') + data.option.version,
      );
      break;
    }
    case 'download':
    case 'local':
      ready = data;
      devices = null;
      device = -1;
      written = '';
      if (valid()) render('usb');
      else nav();
      toast(tr('ISO проверен и готов к записи', 'ISO verified and ready to write'));
      break;
    case 'devices':
      devices = data;
      device = -1;
      if (page === 'usb') render(null, false);
      break;
    case 'flash':
      written = ready.url;
      device = -1;
      devices = null;
      render('usb');
      main.scrollTop = main.scrollHeight;
      toast(tr('Данные на флешке проверены', 'USB data verified'));
      break;
    case 'scan':
      parts = data.parts;
      files = null;
      render('files');
      break;
    case 'image':
    case 'mount':
    case 'list':
      files = data;
      folderQuery = '';
      render('files');
      break;
    case 'preview':
      showDialog(`<h3>${esc(previewTitle)}</h3><pre>${esc(data.text || tr('Пустой файл', 'Empty file'))}</pre>`);
      break;
    case 'save':
      toast(tr('Сохранено в ', 'Saved to ') + data.path);
      break;
  }
}
let needScan = false;
function activity(m) {
  let t = $('#activity');
  if (m.event === 'start') {
    job = m.action;
    t.hidden = false;
    main.inert = true;
    document.querySelector('aside').inert = true;
    const labels = {
      latest: tr('Проверка официального источника', 'Checking official source'),
      download: tr('Загрузка ISO', 'Downloading ISO'),
      local: tr('Проверка ISO', 'Verifying ISO'),
      flash: tr('Подготовка USB', 'Preparing USB drive'),
      devices: tr('Поиск USB', 'Looking for USB drives'),
      image: tr('Открытие образа', 'Opening image'),
      scan: tr('Поиск разделов', 'Finding partitions'),
      save: tr('Копирование', 'Copying'),
    };
    t.innerHTML = `<div class="progress"><div class="between"><b id="phase">${labels[job] || tr('Чтение', 'Reading')}</b><span id="amount"></span></div><progress></progress>${m.cancel ? button('cancel', 'close', tr('Отменить', 'Cancel'), 'bare') : ''}</div>`;
  } else if (m.event === 'idle') {
    // The device scan replaces the USB page behind the overlay.
    if (page === 'usb' && (job === 'devices' || job === 'flash')) animateUsb();
    job = '';
    t.hidden = true;
    main.inert = false;
    document.querySelector('aside').inert = false;
    if (needScan) {
      needScan = false;
      send('devices');
    }
  } else {
    $('#phase').textContent = m.phase;
    $('#amount').textContent = m.total
      ? `${size(m.done)} / ${size(m.total)} · ${Math.floor((m.done / m.total) * 100)}%`
      : m.done
        ? size(m.done)
        : '';
    if (m.total) $('progress').value = m.done / m.total;
    else $('progress').removeAttribute('value');
  }
}
chrome.webview.addEventListener('message', ({ data: m }) => {
  switch (m.event) {
    case 'init':
      ({ catalog, docs, config } = m);
      english = m.english;
      document.documentElement.lang = tr('ru', 'en');
      motionEnabled = m.motion;
      applyMotion();
      if (m.plan) {
        ({ id, opt, guided, checks } = m.plan);
        selection[id] = opt;
      }
      render();
      break;
    case 'config':
      config = m.config;
      history = [];
      render('settings');
      toast(config.model ? tr('Настройки сохранены', 'Settings saved') : tr('Настройки удалены', 'Settings removed'));
      break;
    case 'docs':
      indexed = m.indexed;
      syncing = m.active;
      if ($('#doclist')) $('#doclist').innerHTML = doclist();
      break;
    case 'start':
    case 'progress':
    case 'idle':
      activity(m);
      break;
    case 'result':
      result(m.action, m.data);
      if (['download', 'local'].includes(m.action)) needScan = true;
      break;
    case 'saved':
      toast(tr('План сохранён в ', 'Plan saved to ') + m.path);
      break;
    case 'lookup':
      if ($('#results') && $('#lookup').value.trim() === m.text)
        $('#results').innerHTML = excerpts(m.passages);
      break;
    case 'answer':
      history.push({ ...m.data, role: 'assistant' });
      thinking = false;
      if (page === 'ai') {
        render();
        reveal([$('#messages .msg:last-child')], '0 8px');
      } else toast(tr('Tux Assistant ответил', 'Tux Assistant replied'));
      break;
    case 'error':
      if (m.action === 'ask') {
        thinking = false;
        if (history.at(-1)?.role === 'user') question = history.pop().text;
        if (page === 'ai') render();
      }
      if (m.action === 'flash') {
        device = -1;
        written = '';
        if (page === 'usb') render();
      }
      toast(m.message, true);
      break;
  }
});
const artixWiki = 'https://wiki.artixlinux.org/Main/Installation';
const archWiki = 'https://wiki.archlinux.org/title/Installation_guide';
send('init');
