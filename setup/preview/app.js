'use strict';
const $ = id => document.getElementById(id), version = '0.14.0-alpha', old = '0.13.1-alpha';
const paths = {
  scan:
      'M3 8V5a2 2 0 0 1 2-2h3m8 0h3a2 2 0 0 1 2 2v3m0 8v3a2 2 0 0 1-2 2h-3M8 21H5a2 2 0 0 1-2-2v-3M2 12h20M7 8h10M7 16h10',
  shield: 'M12 2 3.5 5.5V11q0 7 8.5 11 8.5-4 8.5-11V5.5ZM8.5 11.5l2.5 2.6 4.9-5',
  layers: 'm12 2 10 5-10 5L2 7zM2 12l10 5 10-5M2 17l10 5 10-5',
  x: 'M6 6l12 12M18 6 6 18',
  right: 'M5 12h14m-6-6 6 6-6 6',
  left: 'M19 12H5m6-6-6 6 6 6',
  down: 'm6 9 6 6 6-6',
  chev: 'm9 6 6 6-6 6',
  check: 'm4 12 5 5L20 6',
  circle: 'M22 12a10 10 0 1 1-20 0 10 10 0 0 1 20 0M7.5 12l3 3 6-6',
  warn: 'M10.4 4a1.9 1.9 0 0 1 3.2 0l8 14a1.9 1.9 0 0 1-1.6 2.8H4A1.9 1.9 0 0 1 2.4 18zM12 9v4m0 3v.5',
  help: 'M22 12a10 10 0 1 1-20 0 10 10 0 0 1 20 0M9 9a3 3 0 0 1 6 0c0 2.5-3 2.3-3 4.5M12 17v.1',
  info: 'M22 12a10 10 0 1 1-20 0 10 10 0 0 1 20 0M12 16v-5m0-3v.1',
  reset: 'M3 4v6h6M3 10a9 9 0 1 1 1 7',
  spin: 'M21 12a9 9 0 1 1-9-9',
  sliders: 'M3 6h4m4 0h10M3 12h10m4 0h4M3 18h4m4 0h10M7 4v4h4V4zm6 6v4h4v-4zm-6 6v4h4v-4z',
  ext: 'M6 18 18 6M7 6h11v11',
  flask: 'M8 3h8M10 3v7L4 20q0 1 1 1h14q1 0 1-1l-6-10V3M8 14h8',
  pc: 'M4 3h16q2 0 2 2v10q0 2-2 2H4q-2 0-2-2V5q0-2 2-2M12 17v4m-5 0h10',
  folder: 'M2 18V5q0-1 2-1h5l3 3h8q2 0 2 2v9q0 2-2 2H4q-2 0-2-2ZM3 10h18',
  update: 'M12 3v12m-5-5 5 5 5-5M4 16v3a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2v-3',
  repair: 'M20 4l-4 4-3-3 4-4a6 6 0 0 0-7 8L3 16a3 3 0 0 0 5 5l7-7a6 6 0 0 0 5-10Z',
  add: 'M12 5v14M5 12h14',
  remove: 'M3 6h18M9 6V3h6v3M6 6l1 15h10l1-15m-8 3v9m4-9v9',
  save: 'M5 3h11l5 5v13H3V3zM7 3v6h9V3M7 21v-8h10v8',
  lock: 'M5 10h14v11H5ZM8 10V7a4 4 0 0 1 8 0v3',
  pad: 'M7 6h10c3 0 4 4 5 11 0 4-3 3-5 0l-1-1H8l-1 1c-2 3-5 4-5 0C3 10 4 6 7 6ZM6 11h4M8 9v4m7-1h.2m2.6-2h.2',
};
function ic(n, cl = '') {
  return '<svg aria-hidden="true" class="' + cl +
      '" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="' +
      paths[n] + '"/></svg>'
}
document.querySelectorAll('[data-icon]').forEach(a => a.innerHTML = ic(a.dataset.icon));
const esc = s => String(s)
                     .replaceAll('&', '&amp;')
                     .replaceAll('<', '&lt;')
                     .replaceAll('>', '&gt;')
                     .replaceAll('"', '&quot;');
const btn = (action, label, cls = '', disabled = false) => '<button type="button" data-a="' + action +
    '" class="' + cls + '" ' + (disabled ? 'disabled' : '') + '>' + label + '</button>';
const link = (url, t) =>
    '<a target="_blank" rel="noopener noreferrer" href="' + url + '">' + t + ' ' + ic('ext') + '</a>';
const info = (s, kind = '') => '<div class="info ' + kind + '">' +
    ic(kind == 'warn'        ? 'warn' :
           kind == 'success' ? 'circle' :
                               'info') +
    '<div>' + s + '</div></div>';
const line = (s, right = '', i = 'circle', color = 'ok') =>
    '<div class="line">' + ic(i, color) + '<span>' + s + '</span><b>' + right + '</b></div>';
const row = (a, i, t, d) =>
    btn(a,
        '<span class="icon">' + ic(i) + '</span><div class="details"><h3>' + t + '</h3><p>' + d +
            '</p></div>' + ic('chev'),
        'actionrow');
const heading = (t, d) => '<h1 tabindex="-1">' + t + '</h1><p class="lead">' + d + '</p>';
const scenarios = [
  ['fresh', 'layers', 'Fresh install', 'Two emulators, no Kerosene'],
  ['mixed', 'scan', 'Mixed setup', 'Update LARP and install on VODKA'],
  ['maintenance', 'repair', 'Maintenance', 'Update, repair, add or remove'],
  ['addons', 'layers', 'Install addons only', 'Add two example plugins to a working copy'],
  ['none', 'folder', 'No matches', 'Choose a folder manually'],
  ['open', 'pad', 'Game running', 'Close the simulated game and retry'],
  ['conflict', 'warn', 'Loader conflict', 'Back up another loader or skip the target'],
  ['locked', 'lock', 'Read-only folder', 'Resolve a write permission problem'],
  ['failure', 'reset', 'Interrupted install', 'Roll back the changes and try again']
];
const names = [
  'LARP', 'VODKA', 'VIctory', 'Darner', 'Nerr', 'LARP-AMD', 'VODKA-RDNA', 'GIMZZY', 'LARP-More-Better',
  'LarpCity', 'bandaid', 'MiniXS', 'SHADDER', 'foxhound', 'Ocean Drive'
];
const key = n => n === 'Darner'                        ? 'F6' :
    n === 'Nerr'                                       ? 'F5' :
    ['VIctory', 'foxhound', 'Ocean Drive'].includes(n) ? 'F7' :
                                                         'F4';
const pack = n => ['F7', 'F6'].includes(key(n)) ? 'VIctory / Darner' : 'LARP';
const folder = n => (n === 'VODKA' ? 'E:' : 'D:') + '\\Games\\' + n;
const make = (n, v = '', path = folder(n)) => ({
  n,
  path,
  v,
  damaged: false,
  shared: false,
  conflict: false,
  consent: false,
  locked: false,
  running: false,
  backup: false,
  replace: false
});
let scene, screen, targets, sel, action, terms, tab, backTo, stack, logVisible, attempt, timer, scanning,
    done, stepTitle, ended, rollback, progress, origin;
const selected = () => targets.filter(t => sel.has(t));
const installed = () => targets.filter(t => t.v);
const sample = ['Night Drive', 'Photo Tools', 'Radio Pack'];
let plugins, trust, updates, autoAddons;
function clearOptions() {
  plugins = new Set();
  trust = false;
  updates = true;
  autoAddons = false
}
const verbs = {
  setup: 'Install',
  update: 'Update',
  repair: 'Repair',
  remove: 'Uninstall',
  add: 'Install',
  addons: 'Install addons'
};
const op = t => action === 'addons' ? 'Addons only' :
    action === 'remove'             ? 'Uninstall' :
    action === 'repair'             ? 'Repair' :
    !t.v                            ? 'Install' :
    t.v === version                 ? 'Repair' :
                                      'Update';
const isBad = t => t.running || t.locked || (t.conflict && !t.consent);
function init(s = 'fresh') {
  stop();
  scene = s;
  targets = s === 'none' ? [] : [make('LARP'), make('VODKA')];
  clearOptions();
  if (s === 'mixed' || s === 'maintenance' || s === 'addons') targets[0].v = old;
  if (s === 'addons') {
    action = 'addons';
    sel = new Set([targets[0]]);
    stack = ['welcome'];
    terms = false;
    attempt = 0;
    tab = 0;
    done = [];
    ended = false;
    show('select');
    return
  }
  if (s === 'maintenance') {
    Object.assign(targets[1], {v: version, damaged: true, shared: true});
    targets[0].backup = true;
    targets.push(make('Darner'))
  }
  if (s === 'open') targets[0].running = true;
  if (s === 'locked') targets[1].locked = true;
  if (s === 'conflict') targets[1].conflict = true;
  terms = false;
  attempt = 0;
  tab = 0;
  action = 'setup';
  stack = [];
  sel = new Set(targets);
  done = [];
  ended = false;
  show(s === 'maintenance' ? 'manage' : 'welcome')
}
function stop() {
  clearInterval(timer);
  scanning = false
}
function go(next) {
  stack.push(screen);
  show(next)
}
function back() {
  stop();
  show(stack.pop() || 'welcome')
}
function show(next) {
  screen = next;
  render();
  $('content').scrollTop = 0;
  const h = document.querySelector('h1');
  if (h) h.focus({preventScroll: true})
}
function panel(label, num, html, controls) {
  const stepNames = ['Welcome', 'Licence', 'Locations', 'Review', 'Finish'];
  $('steps').innerHTML = '<div class="stepRow"><b>' + label + '</b><div class="bars" aria-label="Step ' +
      num + ' of 5">' +
      stepNames
          .map(
              (x, j) => '<span class="' +
                  (j + 1 === num ? 'current' :
                       j < num   ? 'past' :
                                   '') +
                  '"></span>')
          .join('') +
      '</div></div>';
  $('content').innerHTML = '<article>' + html + '</article>';
  $('foot').innerHTML = controls;
}
const space = '<div class="spacer"></div>';
function nav(a = 'next', name = 'Next', disable = false, allow = true) {
  return btn('cancel', 'Cancel') + space + (allow ? btn('back', 'Back', 'secondary') : '') +
      btn(a, name + ' ' + ic('right'), 'primary', disable)
}
function start(a) {
  action = a;
  sel = new Set();
  terms = false;
  tab = 0;
  clearOptions();
  if (targets.length === 1 && a !== 'remove' && eligible().length === 1 && !(a === 'setup' && targets[0].v))
    sel.add(targets[0]);
  go(a === 'remove' || a === 'addons' ? 'select' : 'terms')
}
function eligible() {
  return targets.filter(
      t => action === 'setup' ||
          (action === 'add'        ? !t.v :
               action === 'update' ? t.v && t.v !== version :
                                     !!t.v))
}
function render() {
  if (screen === 'welcome') {
    panel(
        'Step 1 of 5', 1,
        '<div class="welcome">' +
            heading(
                'Welcome to<br><span class="accent">Kerosene Setup</span>',
                'Get the GTA VI story mode menu ready to use with your favourite emulator.') +
            '<div class="features">' +
            row('begin', 'layers', 'Install Kerosene',
                'Include ViceHook, controller support and optional addons.') +
            row('task:addons', 'add', 'Install addons only', 'Add plugins to an existing installation.') +
            row('manage', 'repair', 'Manage installations',
                'Check for updates, repair or uninstall an existing copy.') +
            '</div></div>',
        nav('begin', 'Next', false, false));
    return
  }
  if (screen === 'terms') {
    panel(
        'Step 2 of 5', 2,
        heading(
            'Licence & notices',
            'Kerosene is for offline story mode only. Review the included licences before continuing.') +
            '<div class="tabs">' +
            ['Kerosene', 'ViceHook', 'Third parties']
                .map((t, i) => btn('tab:' + i, t, i === tab ? 'active' : ''))
                .join('') +
            '</div>' +
            '<pre tabindex="0" aria-label="Licence text">' + esc(docs[tab]) +
            '</pre><label class="agree"><input type="checkbox" id="terms" ' + (terms ? 'checked' : '') +
            '>I accept the licences and understand the story mode restriction.</label>',
        nav('locate', 'Next', !terms));
    return
  }
  if (screen === 'manage') {
    panel(
        'Maintenance', 1,
        heading(
            'Manage Kerosene',
            installed().length + ' installation' + (installed().length === 1 ? '' : 's') +
                ' found. Choose what you’d like to do.') +
            '<div class="stack">' +
            row('task:update', 'update', 'Update Kerosene',
                installed().some(t => t.v !== version) ? 'Upgrade older copies to v' + version + '.' :
                                                         'All installed copies are up to date.') +
            row('task:repair', 'repair', 'Repair installation',
                'Verify files and replace missing components.') +
            row('task:addons', 'layers', 'Install addons only', 'Keep your current menu and settings.') +
            row('task:add', 'add', 'Add another emulator', 'Install Kerosene in another location.') +
            row('task:remove', 'remove', 'Uninstall Kerosene', 'Keep personal data and shared components.') +
            '</div>' + btn('inventory', 'View installed versions', 'link'),
        btn('cancel', 'Close') + space + btn('updates', 'Check for updates', 'secondary'));
    return
  }
  if (screen === 'select') {
    const many = eligible(), choosing = ['setup', 'add'].includes(action);
    let title = choosing    ? 'Choose emulators' :
        action === 'addons' ? 'Install addons only' :
        action === 'remove' ? 'Select copies to remove' :
        action === 'update' ? 'Update Kerosene' :
                              'Repair Kerosene';
    const help = choosing ?
        'Select one or more locations. Setup chooses the right package for each emulator.' :
        action === 'remove' ?
        'Only the selected copies of Kerosene will be removed.' :
        action === 'addons' ?
        'Select one or more existing installations. Kerosene and ViceHook will stay as they are.' :
        'Choose which installations to ' + verbs[action].toLowerCase() + '.';
    panel(
        'Step 3 of 5', 3,
        heading(title, help) +
            (scanning ?
                 '<div class="lines"><div class="line"><span class="spin">' + ic('spin') +
                     '</span>Checking saved locations and common folders…</div></div>' :
                 (many.length ?
                      '<div class="stack">' +
                          many.map(t => {
                                const badge = t.damaged ? 'Missing files' : t.v ? op(t) : 'New install';
                                return '<label class="choice"><input type="checkbox" data-index="' +
                                    targets.indexOf(t) + '" ' + (sel.has(t) ? 'checked' : '') +
                                    '><div class="details"><h3>' + t.n + '</h3><p>' + esc(t.path) + '</p>' +
                                    (t.v ? '<p>Kerosene v' + t.v + '</p>' : '') + '</div><span class="pill ' +
                                    (t.damaged ? 'amber' :
                                         !t.v  ? 'ok' :
                                                 '') +
                                    '">' + badge + '</span></label>'
                              })
                              .join('') +
                          '</div>' :
                      info(
                          choosing ?
                              'No new installations found. Browse to the folder containing your emulator.' :
                              'No eligible copies. ' + btn('begin', 'Install Kerosene', 'link') + ' or ' +
                                  btn('scene:maintenance', 'try an installed copy', 'link'))) +
                     (choosing ? '<div class="h">' + btn('browse', ic('folder') + ' Browse…', 'small') +
                              btn('rescan', ic('reset') + ' Search again', 'link') + '</div>' :
                                 '') +
                     '<div class="muted" style="margin-top:14px" id="count">' + sel.size + ' selected</div>'),
        nav('options', action === 'remove' ? 'Review' : 'Next', !sel.size || scanning));
    return
  }
  if (screen === 'options') {
    const solo = action === 'addons';
    const option = (id, label, value, help) => '<label class="agree"><input type="checkbox" id="' + id +
        '" ' + (value ? 'checked' : '') + '>' + label + '</label><div class="muted">' + help + '</div>';
    let ui =
        heading(
            solo ? 'Choose your addons' : 'Addons & updates',
            'Try sample folders from the Addons folder beside Setup or choose individual plugins. No files are read.') +
        '<div class="h" style="margin:17px 0 10px">' +
        btn('folders', ic('folder') + ' Add folder…', 'small') +
        btn('nearby', ic('scan') + ' Find nearby', 'small') + '</div>' +
        (plugins.size ? '<div class="lines">' +
                 [...plugins]
                     .map(
                         i => line(
                             sample[i] + '<div class="muted">Addons\\' + sample[i] + '\\' +
                                 sample[i].replaceAll(' ', '') + '.asi</div>',
                             btn('drop:' + i, 'Remove', 'link'), 'layers'))
                     .join('') +
                 '</div>' :
                        info(
                            solo ? 'Add one or more plugins to continue. Only addon files will change.' :
                                   'Addons are optional. You can also install them later.'));
    if (!solo)
      ui += option(
                'updates', 'Keep Kerosene up to date', updates,
                'Check automatically in game. You choose when to install a release.') +
          option(
                'autoAddons', 'Automatic updates for Workshop addons', autoAddons,
                'Workshop can update eligible addons at startup. Local-only plugins are excluded.');
    panel('Step 3 of 5', 3, ui, nav('review', 'Review', solo && !plugins.size));
    return
  }
  if (screen === 'review') {
    const a = selected(), block = a.some(isBad), remove = action === 'remove', v = verbs[action];
    let b = heading(
        block ? 'One more step' : 'Ready to ' + v.toLowerCase(),
        remove ? 'Review the selected copies before removing Kerosene.' :
                 'Check the locations and components before continuing.');
    b += '<div class="lines">' +
        a.map(
             t => line(
                 '<strong>' + t.n + '</strong> · ' + op(t) + '<div class="muted">' + esc(t.path) + '</div>',
                 btn('files:' + targets.indexOf(t), 'Details', 'link'), isBad(t) ? 'warn' : 'circle',
                 isBad(t) ? 'amber' : 'ok'))
            .join('') +
        '</div>';
    if (block)
      b +=
          a.filter(isBad)
              .map(
                  t => info(
                      '<strong>' + t.n + '</strong> · ' +
                          (t.running    ? 'The game is running. Close it before continuing.' :
                               t.locked ? 'The folder is read-only. Check access or choose another folder.' :
                                          'Another loader already uses xinput1_4.dll. Review the conflict.') +
                          '<br>' + btn('resolve:' + targets.indexOf(t), 'Resolve ' + ic('right'), 'link'),
                      'warn'))
              .join('');
    else
      b +=
          '<div class="checks">' +
          [
            'Game closed', 'Folders writable',
            a.some(t => t.consent) ? 'Loader backup agreed' : 'No loader conflicts'
          ].map(s => '<span>' + ic('check', 'ok') + s + '</span>')
              .join('') +
          '</div>' +
          info(
              remove ?
                  'Keep saves, settings, themes, bookmarks and addons. Restore backed-up loaders where available. Shared ViceHook files stay in place.' :
                  action === 'addons' ?
                  'Keep existing Kerosene, ViceHook and settings. Only the selected addon files will change.' :
                  'Kerosene v' + version + ' and ViceHook. Replaced files are backed up. Update checks ' +
                      (updates ? 'on' : 'off') + ' · Automatic Workshop addon updates ' +
                      (autoAddons ? 'on' : 'off') + '.');
    if (plugins.size)
      b += '<div class="lines">' +
          [...plugins]
              .map(i => line(sample[i].replaceAll(' ', '') + '.asi', 'Example addon', 'layers'))
              .join('') +
          '</div><label class="agree"><input type="checkbox" id="trust" ' + (trust ? 'checked' : '') +
          '>I trust these addons. Native plugins run code as my Windows account.</label>';
    panel('Step 4 of 5', 4, b, nav('confirm', v, block || (plugins.size && !trust)));
    return
  }
  if (screen === 'progress') {
    renderProgress();
    return
  }
  if (screen === 'failed') {
    panel(
        'Step 4 of 5', 4,
        '<div class="bigIcon error">' + ic('reset') + '</div>' +
            heading(
                'Changes rolled back',
                rollback === 'cancel' ?
                    'Setup was cancelled. The previous state of each selected folder has been restored.' :
                    'File verification failed for ' + done.at(-1).n +
                        '. Setup restored the previous state of each selected folder.') +
            info(
                'No changes were kept. You can retry the same selection or go back and change the locations.',
                'success') +
            btn('log', 'View details', 'link'),
        nav('retry', 'Retry'));
    return
  }
  if (screen === 'finish') {
    const removed = action === 'remove';
    panel(
        'Step 5 of 5', 5,
        '<div class="bigIcon">' + ic('check') + '</div>' +
            heading(
                removed                 ? 'Kerosene removed' :
                    action === 'addons' ? 'Addons installed' :
                                          'You’re good to go!',
                removed ?
                    'Personal data has been kept. Other mods and shared components are untouched.' :
                    'Launch your game as usual. In story mode, use the key shown beside your emulator.') +
            '<div class="lines">' +
            done.map(
                    t => line(
                        '<strong>' + t.n + '</strong> · ' + t.outcome,
                        removed ? '' : '<span class="key">' + key(t.n) + '</span>'))
                .join('') +
            '</div>' +
            (removed ?
                 '' :
                 info(
                     '<strong>Controller</strong> &nbsp; RB + D-pad Left on Xbox or R1 + Left on PlayStation.')) +
            '<div class="h" style="margin-top:12px">' + btn('log', 'View report', 'link') +
            (!removed ? btn('controls', 'View controls ' + ic('pad'), 'link') : '') + '</div>',
        btn('home', installed().length ? 'Manage installs' : 'New setup') + space +
            btn('finish', 'Finish ' + ic('check'), 'primary'));
    return
  }
  if (screen === 'closed') {
    panel(
        'Preview', 1,
        heading(
            'Setup closed',
            'The preview keeps your simulated changes until you reset it or reload this page.') +
            '<div class="stack">' +
            row('home', 'reset', 'Reopen setup',
                installed().length ? 'Manage the copies you just configured.' :
                                     'Return to the start of the wizard.') +
            row('scenarios', 'sliders', 'Try another scenario',
                'See how setup handles different situations.') +
            '</div>',
        space + btn('reset', 'Reset preview', 'secondary'));
    return
  }
}
