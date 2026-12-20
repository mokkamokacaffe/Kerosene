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
let scene, screen, targets, sel, action, terms, tab, stack, logVisible, attempt, timer, scanning,
    done, rollback, progress;
const selected = () => targets.filter(t => sel.has(t));
const installed = () => targets.filter(t => t.v);
const sample = ['Night Drive', 'Photo Tools', 'Radio Pack'];
let plugins, trust, drafts;
function clearOptions() {
  plugins = new Set();
  trust = false;
  drafts = new Map()
}
// Each location keeps its own draft through Back, rescans and changes to the selection.
function preferences(t) {
  if (!drafts.has(t)) drafts.set(t, {updates: t.updates ?? true, autoAddons: t.autoAddons ?? false});
  return drafts.get(t)
}
function setting(id) {
  const values = new Set(selected().map(t => preferences(t)[id]));
  return values.size === 1 ? values.values().next().value : null
}
function updateSummary({updates, autoAddons}) {
  return 'Update checks ' + (updates ? 'on' : 'off') + ' · Automatic Workshop addon updates ' +
      (autoAddons ? 'on' : 'off')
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
function taskVerb() {
  const locations = selected();
  const ops = new Set(locations.map(op));
  if (ops.size > 1) return 'Apply changes';
  return action === 'setup' && locations.length ? op(locations[0]) : verbs[action]
}
function plan(t) {
  if (action === 'addons') return 'Keep v' + t.v;
  if (action === 'remove') return 'Remove v' + t.v;
  return op(t) + ' ' + (t.v && t.v !== version ? 'v' + t.v + ' → ' : '') + 'v' + version
}
const targetLabel = (t, note = '') => '<strong>' + t.n + '</strong>' + (note ? ' · ' + note : '') +
    '<div class="muted path">' + esc(t.path) + '</div>';
const isBad = t => t.running || t.locked || (t.conflict && !t.consent);
function init(s = 'fresh') {
  stop();
  scene = s;
  targets = s === 'none' ? [] : [make('LARP'), make('VODKA')];
  clearOptions();
  if (s === 'mixed' || s === 'maintenance' || s === 'addons') targets[0].v = old;
  if (s === 'mixed') Object.assign(targets[0], {updates: false, autoAddons: true});
  if (s === 'addons') {
    action = 'addons';
    sel = new Set([targets[0]]);
    stack = ['welcome'];
    terms = false;
    attempt = 0;
    tab = 0;
    done = [];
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
function panel(label, html, controls) {
  const stages = ['terms', 'select', 'options', 'review', 'finish'].filter(
      s => (s !== 'terms' || !['remove', 'addons'].includes(action)) &&
          (s !== 'options' || action !== 'remove'));
  const step = stages.indexOf(['progress', 'failed'].includes(screen) ? 'review' : screen);
  const bars = stages.map((_, j) => '<span class="' +
      (j === step ? 'current' : j < step ? 'past' : '') + '"></span>').join('');
  $('steps').innerHTML = '<div class="stepRow"><b>' +
      (step >= 0 ? 'Step ' + (step + 1) + ' of ' + stages.length + ' · ' : '') + label + '</b>' +
      (step >= 0 ? '<div class="bars" aria-hidden="true">' + bars + '</div>' : '') +
      '</div>';
  $('content').innerHTML = '<article>' + html + '</article>';
  $('foot').innerHTML = controls;
}
const space = '<div class="spacer"></div>';
function nav(a, name, disable = false) {
  return btn('cancel', 'Cancel') + space + btn('back', 'Back', 'secondary') +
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
  return targets.filter(t => {
    if (action === 'setup') return !t.v || t.v === version || t.v === old;
    if (action === 'add') return !t.v;
    if (action === 'update') return t.v === old;
    if (action === 'repair') return t.v === version;
    return !!t.v
  })
}
function locationCount() {
  return sel.size ? sel.size + ' of ' + eligible().length + ' selected' :
                    'Select at least one location to continue.'
}
function noCopies() {
  panel(
      'Offline preview',
      heading('No Kerosene copies found',
              'This example starts without Kerosene. Install it first, or try a scenario with an existing copy.') +
          '<div class="stack">' +
          row('begin', 'layers', 'Install Kerosene', 'Choose an emulator and review the setup options.') +
          row('scene:' + (screen === 'manage' ? 'maintenance' : 'addons'), 'flask', 'Try an installed copy',
              'Reset the preview with sample installations.') + '</div>',
      btn('cancel', 'Close') + space + btn('back', 'Back', 'secondary'))
}
function render() {
  if (screen === 'welcome') {
    panel(
        'Offline preview',
        '<div class="welcome">' +
            heading(
                'Welcome to<br><span class="accent">Kerosene Setup</span>',
                'Try setting up the GTA VI story mode menu. This preview uses sample folders and leaves your PC unchanged.') +
            '<div class="features">' +
            row('begin', 'layers', 'Install Kerosene',
                'Choose your emulator. Setup includes ViceHook and controller support.') +
            row('task:addons', 'add', 'Install addons only', 'Add plugins to a copy you already have.') +
            row('manage', 'repair', 'Manage installations',
                'Update, repair or remove Kerosene.') +
            '</div></div>',
        btn('cancel', 'Close') + space + btn('guide', ic('help') + ' Before you start', 'link'));
    return
  }
  if (screen === 'terms') {
    panel(
        'Licence',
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
        nav('locate', 'Find emulators', !terms));
    return
  }
  if (screen === 'manage') {
    const copies = installed(), older = copies.filter(t => t.v === old);
    const current = copies.filter(t => t.v === version), damaged = current.filter(t => t.damaged);
    if (!copies.length) return noCopies();
    panel(
        'Maintenance',
        heading(
            'Manage Kerosene',
            copies.length + ' simulated installation' + (copies.length === 1 ? '' : 's') + ' · ' +
                btn('inventory', 'View versions and folders', 'link')) +
            '<div class="stack maintenance">' +
            (older.length ? row('task:update', 'update', 'Update Kerosene',
                'Get v' + version + ' for ' + older.map(t => t.n).join(', ') + '.') : '') +
            (current.length ? row('task:repair', 'repair', 'Repair installation',
                damaged.length ? 'Missing files in ' + damaged.map(t => t.n).join(', ') + '.' :
                                 'Check for missing or damaged files.') : '') +
            row('task:addons', 'layers', 'Install addons only', 'Keep your current menu and settings.') +
            row('task:add', 'add', 'Add another emulator', 'Install a new copy in a different folder.') +
            row('task:remove', 'remove', 'Uninstall Kerosene', 'Keep your saves, settings and addons.') +
            '</div>',
        (stack.length ? btn('back', 'Back') : btn('cancel', 'Close')) + space +
            btn('updates', ic('update') + ' Check for updates', 'secondary'));
    return
  }
  if (screen === 'emptyAddons') return noCopies();
  if (screen === 'select') {
    const many = eligible(), choosing = ['setup', 'add'].includes(action);
    if (!many.length && !choosing) return noCopies();
    let title = choosing    ? 'Choose emulators' :
        action === 'addons' ? 'Install addons only' :
        action === 'remove' ? 'Select copies to remove' :
        action === 'update' ? 'Update Kerosene' :
                              'Repair Kerosene';
    const help = action === 'setup' && many.some(t => t.v) ?
        'Select folders to install, update or repair. Existing Kerosene files will be backed up before replacement.' :
        choosing ?
        'Select the folders you use to start the game. Setup chooses the right files for each emulator.' :
        action === 'remove' ?
        'Only the selected copies of Kerosene will be removed.' :
        action === 'addons' ?
        'Select one or more existing installations. Kerosene and ViceHook will stay as they are.' :
        action === 'repair' ?
        'Repair copies of v' + version + '. For older versions, choose Update in Manage Kerosene.' :
        'Select the copies to update to v' + version + '. Your settings and saves will be kept.';
    panel(
        'Locations',
        heading(!scanning && !many.length ? (action === 'add' ? 'Add another emulator' : 'No emulators found') : title,
                !scanning && !many.length ? 'Add an example folder to continue. This preview can’t search your PC.' : help) +
            (scanning ?
                 '<div class="lines"><div class="line"><span class="spin">' + ic('spin') +
                     '</span>Looking for sample emulator folders…</div></div>' :
                 (many.length ?
                      '<div class="stack">' +
                          many.map(t => {
                                const badge = t.damaged ? 'Missing files' : t.v ? op(t) : 'New install';
                                return '<label class="choice"><input type="checkbox" data-index="' +
                                    targets.indexOf(t) + '" ' + (sel.has(t) ? 'checked' : '') +
                                    '><div class="details"><h3>' + t.n + '</h3><p class="path">' + esc(t.path) + '</p>' +
                                    (t.v ? '<p>Kerosene v' + t.v + '</p>' : '') + '</div><span class="pill ' +
                                    (t.damaged ? 'amber' :
                                         !t.v  ? 'ok' :
                                                 '') +
                                    '">' + badge + '</span></label>'
                              })
                              .join('') +
                          '</div>' :
                      info('Choose <strong>Add folder</strong>, select an emulator and use its example path. The folder should contain the emulator you start the game with.')) +
                     (choosing ? '<div class="h browse">' + btn('browse', ic('folder') + ' Add folder…', 'small') +
                              btn('rescan', ic('reset') + ' Search again', 'link') + '</div>' :
                                 '') +
                     (many.length ? '<div class="muted" role="status" id="count">' + locationCount() + '</div>' : '')),
        nav('options', action === 'remove' ? 'Review' : 'Next', !sel.size || scanning));
    return
  }
  if (screen === 'options') {
    const solo = action === 'addons';
    const option = (id, label, help) => {
      const value = setting(id);
      return '<label class="agree"><input type="checkbox" id="' + id + '" aria-describedby="' + id +
          'Help" ' + (value ? 'checked' : '') + '>' + label + '</label><div class="muted optionHelp" id="' +
          id + 'Help"><strong class="amber" ' + (value === null ? '' : 'hidden') +
          '>Different settings. </strong>' + help + '</div>'
    };
    let ui =
        heading(
            solo ? 'Choose your addons' : 'Addons & updates',
            (solo ? 'Choose at least one sample addon' : 'Addons are optional. You can install them later') +
                (solo ? ' for ' + sel.size + ' selected location' + (sel.size === 1 ? '' : 's') : '') + '.') +
        '<div class="h" style="margin:17px 0 10px">' +
        btn('folders', ic('folder') + ' Add folder…', 'small') +
        btn('nearby', ic('scan') + ' Find nearby addons', 'small') + '</div>' +
        (plugins.size ? '<div class="lines pluginList">' +
                 [...plugins]
                     .map(
                         i => line(
                             sample[i] + '<div class="muted">Addons\\' + sample[i] + '\\' +
                                 sample[i].replaceAll(' ', '') + '.asi</div>',
                             btn('drop:' + i, 'Remove', 'link'), 'layers'))
                     .join('') +
                 '</div>' :
                        info('Use Add folder for one sample or Find nearby addons for both examples beside Setup. No files are read.'));
    if (!solo) {
      const mixed = setting('updates') === null || setting('autoAddons') === null;
      ui += (sel.size > 1 ? '<p class="muted scope">Changes apply to all ' + sel.size +
                                ' folders. <span id="mixedHelp" ' + (mixed ? '' : 'hidden') +
                                '>Leave a box with a dash unchanged to keep each folder’s setting.</span></p>' : '') +
          option(
                'updates', 'Check for Kerosene updates',
                'Get a notice in game. You decide when to install.') +
          option(
                'autoAddons', 'Update Workshop addons automatically',
                'Update at startup. This excludes local addons.');
    }
    panel('Options', ui, nav('review', 'Review', solo && !plugins.size));
    if (!solo) {
      for (const id of ['updates', 'autoAddons']) $(id).indeterminate = setting(id) === null
    }
    return
  }
  if (screen === 'review') {
    const a = selected(), block = a.some(isBad), remove = action === 'remove', v = taskVerb();
    const settings = !remove && action !== 'addons';
    const mixed = settings && (setting('updates') === null || setting('autoAddons') === null);
    let b = heading(
        block ? 'Check these locations' : 'Ready to ' + v.toLowerCase(),
        block ? 'Resolve the warning or skip that folder to continue.' :
            'Review ' + a.length + ' selected folder' + (a.length === 1 ? '' : 's') +
                '. These changes are simulated.');
    b += '<div class="lines reviewList">' +
        a.map(
             t => line(
                 targetLabel(t, plan(t)) + (mixed ? '<div class="muted">' +
                     updateSummary(preferences(t)) + '</div>' : ''),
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
                  'Includes ViceHook. Replaced files are backed up. Your saves stay in place.' +
                      (mixed ? '' : '<br>' + updateSummary(preferences(a[0])) + '.'));
    if (plugins.size)
      b += '<div class="addonSummary"><strong>Sample addons</strong> · ' +
          [...plugins].map(i => sample[i].replaceAll(' ', '') + '.asi').join(', ') +
          '</div><label class="agree"><input type="checkbox" id="trust" ' + (trust ? 'checked' : '') +
          '>I trust these addons. Native plugins run code as my Windows account.</label>';
    panel('Review', b, nav('confirm', v, block || (plugins.size && !trust)));
    return
  }
  if (screen === 'progress') {
    renderProgress();
    return
  }
  if (screen === 'failed') {
    panel(
        'Rolled back',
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
        'Preview complete',
        '<div class="bigIcon">' + ic('check') + '</div>' +
            heading(
                removed                 ? 'Kerosene removed' :
                    action === 'addons' ? 'Addons installed' :
                    done.every(t => t.kind === 'Repair') ? 'Kerosene repaired' :
                    done.every(t => t.kind === 'Update') ? 'Kerosene updated' :
                                              'Setup complete',
                removed ?
                    'Your saves, settings and addons were kept in the simulation. No files changed on your PC.' :
                    'No files changed on your PC. After a real installation, use the key beside your emulator in offline story mode.') +
            '<div class="lines">' +
            done.map(
                    t => line(
                        targetLabel(t, t.outcome),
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
        'Preview',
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
