function scan() {
  stop();
  scanning = true;
  render();
  timer = setTimeout(() => {
    scanning = false;
    render();
    $('announcer').textContent = eligible().length + ' locations found.'
  }, 820)
}
const dialog = $('dialog');
function modal(t, body, controls = '') {
  dialog.innerHTML = '<button class="square dclose" aria-label="Dismiss" data-a="dismiss">' + ic('x') +
      '</button><h2 id="dt">' + t + '</h2>' + body +
      (controls ? '<div class="endrow">' + controls + '</div>' : '');
  if (!dialog.open) dialog.showModal();
  dialog.scrollTop = 0
}
function report() {
  modal(
      'Simulation report',
      '<p class="lead">No files on your PC were read or changed.</p><div class="lines">' +
          done.map(
                  t => line(
                      '<strong>' + t.n + '</strong> · ' + t.outcome + '<div class="muted">' + esc(t.path) +
                          '</div>' + t.notes.map(s => '<div class="muted">' + s + '</div>').join(''),
                      ' ', screen === 'failed' ? 'reset' : 'check'))
              .join('') +
          '</div>',
      btn('dismiss', 'Done', 'primary'))
}
function controls() {
  modal(
      'Open the menu',
      '<p class="lead">Start the game as usual, then use your emulator’s shortcut in story mode.</p><div class="lines">' +
          [
            'LARP, VODKA and most forks', 'Nerr', 'Darner', 'VIctory, foxhound, Ocean Drive',
            'Xbox controller', 'PlayStation controller'
          ]
              .map(
                  (s, i) => line(
                      s, '<span class="key">' + ['F4', 'F5', 'F6', 'F7', 'RB + ←', 'R1 + ←'][i] + '</span>',
                      i < 4 ? 'pc' : 'pad', 'muted'))
              .join('') +
          '</div>',
      btn('dismiss', 'Done', 'primary'))
}
function browse() {
  modal(
      'Choose an emulator folder',
      '<p class="lead">This preview uses example folders. Choose a preset or type a fictional Windows path. Nothing on your PC is scanned.</p><label class="field">Emulator<select id="em">' +
          names.map(n => '<option>' + n + '</option>').join('') +
          '</select></label><label class="field">Example folder<input id="path" type="text" autocomplete="off" maxlength="225" spellcheck="false"></label><div id="err" role="alert" class="muted bad"></div>' +
          info(
              'Select the folder you start the emulator from. The retail game folder alone won’t identify the right mod loader.'),
      btn('dismiss', 'Cancel') + btn('pick', 'Use folder', 'primary'))
  $('em').value = names.find(n => !targets.some(t => t.n === n)) || 'LARP';
  $('path').value = folder($('em').value)
}
function pick() {
  const n = $('em').value, p = $('path').value.trim().replaceAll('/', '\\').replace(/\\+$/, '');
  const match = targets.find(t => t.path.toLowerCase() === p.toLowerCase());
  if (!/^[a-z]:\\[^:*?"<>|]+$/i.test(p) || p.split('\\').some(z => z === '..' || z === '.' || !z) ||
      /[.]exe$/i.test(p)) {
    $('err').textContent = 'Use a full example folder such as ' + folder(n) + '.';
    return
  }
  if (match) {
    $('err').textContent = 'That folder already belongs to ' + match.n + '. Try another location.';
    return
  }
  const t = make(n, '', p);
  targets.push(t);
  sel.add(t);
  dialog.close();
  render();
  const last = document.querySelector('.choice:last-child input');
  last?.focus()
}
function describe(t) {
  if (action === 'addons') {
    modal(
        t.n + ' · Addons only',
        '<p class="lead">Keep Kerosene v' + t.v + ' and all settings.</p><div class="lines">' +
            [...plugins]
                .map(i => line('mods\\' + sample[i].replaceAll(' ', '') + '.asi', 'Add', 'layers'))
                .join('') +
            '</div>',
        btn('dismiss', 'Done', 'primary'));
    return
  }
  const rm = action === 'remove';
  const sub = pack(t.n) === 'VIctory / Darner' ? 'Configured mods folder' :
      t.n === 'MiniXS'                         ? '%LOCALAPPDATA%\\larp\\mods' :
      t.n === 'SHADDER'                        ? 'engine\\mods' :
      t.n === 'Nerr'                           ? 'Runtime mods folder' :
                                                 'mods';
  const loader = ['VODKA', 'VODKA-RDNA'].includes(t.n) ? 'Beside ' + t.n + '’s executable' :
      t.n === 'Nerr'                                   ? 'Runtime folder' :
      pack(t.n) === 'LARP' && !['MiniXS', 'SHADDER', 'LARP-More-Better'].includes(t.n) ? 'bin folder' :
                                                                                         'No separate loader';
  modal(
      t.n + ' · ' + op(t),
      '<p class="lead" style="overflow-wrap:anywhere">' + esc(t.path) + '</p><div class="lines">' +
          line('Package family', pack(t.n), 'layers', 'muted') +
          line('Mod location', sub, 'folder', 'muted') + line('Kerosene.asi', rm ? 'Remove' : version) +
          line(
              'ViceHook.dll',
              rm ? (t.shared ? 'Keep shared copy' : 'Keep if shared') : 'Verify and include') +
          line(
              'Loader', rm ? (t.backup ? 'Restore backup' : 'Keep unrelated files') : loader, 'info',
              'muted') +
          line('Settings and saves', 'Keep') + '</div>' +
          info(
              t.consent ? 'You chose to back up the existing loader before replacement.' :
                          'Setup only manages Kerosene components. The original game files stay untouched.'),
      btn('dismiss', 'Done', 'primary'))
}
function resolve(t, i) {
  const conflict = t.conflict && !t.consent;
  modal(
      t.running    ? 'Close the game' :
          t.locked ? 'Folder is read-only' :
                     'Another loader detected',
      '<p class="lead">' +
          (t.running ? 'Setup can’t replace files while ' + t.n +
                   ' is running. In this simulation you can mark the game as closed.' :
               t.locked ? 'The selected ' + t.n +
                   ' folder isn’t writable. Simulate restoring access or skip this location.' :
                          'Another mod uses xinput1_4.dll in ' + t.n +
                   '. Replacing it may stop that mod from working. You can skip this emulator or save the original loader before installing.') +
          '</p>' +
          (conflict ?
               info(
                   'Setup will back up the original loader. Uninstall can restore it when no other plugins depend on it.',
                   'warn') :
               ''),
      btn('skip:' + i, 'Skip this location', 'secondary') +
          btn('fix:' + i,
              t.running    ? 'Simulate closing game' :
                  t.locked ? 'Simulate access restored' :
                             'Back up & replace',
              'primary'))
}
function home() {
  stop();
  stack = [];
  terms = false;
  tab = 0;
  sel = new Set(targets);
  action = 'setup';
  logVisible = false;
  show(installed().length ? 'manage' : 'welcome')
}
function steps() {
  return action === 'addons' ?
      [
        'Checking installation folders', 'Checking plugin paths', 'Backing up existing files',
        'Adding selected plugins', 'Verifying addon files'
      ] :
      action === 'remove' ?
      [
        'Checking installed files', 'Saving personal data', 'Removing Kerosene', 'Restoring previous loaders',
        'Verifying removal'
      ] :
      [
        'Checking installation folders', 'Backing up existing files', 'Setting up ViceHook',
        'Installing Kerosene' + (plugins.size ? ' and addons' : ''), 'Verifying installed files'
      ]
}
function renderProgress() {
  panel(
      'Step 4 of 5', 4,
      heading(
          ({
            remove: 'Uninstalling Kerosene',
            addons: 'Installing addons',
            repair: 'Repairing Kerosene',
            update: 'Updating Kerosene'
          })[action] ||
              'Installing Kerosene',
          'Simulating changes for ' + sel.size + ' location' + (sel.size === 1 ? '' : 's') + '.') +
          '<div class="h" style="margin-top:22px"><strong id="phase"></strong><span id="pct"></span></div><div class="progress" id="progress" role="progressbar" aria-label="Operation progress" aria-valuemin="0" aria-valuemax="100"><div id="bar"></div></div><div id="stages" class="lines"></div><div id="details" class="muted" hidden></div>',
      btn('details', logVisible ? 'Hide details' : 'Show details') + space +
          btn('cancel', 'Cancel', 'secondary'));
  drawProgress()
}
function drawProgress() {
  let stage = Math.min(4, Math.floor(progress / 20)), fn = steps();
  $('phase').textContent = fn[stage];
  $('pct').textContent = progress + '%';
  $('bar').style.width = progress + '%';
  $('progress').setAttribute('aria-valuenow', progress);
  $('stages').innerHTML = fn.map(
                                (s, j) => line(
                                    s, '',
                                    j < stage       ? 'circle' :
                                        j === stage ? 'spin' :
                                                      'chev',
                                    j < stage       ? 'ok' :
                                        j === stage ? 'spin' :
                                                      'muted'))
                              .join('');
  $('stages').querySelectorAll('.muted').forEach(el => el.parentElement.style.color = '#9992ac');
  $('details').hidden = !logVisible;
  $('details').textContent =
      'Preview • ' + selected().map(t => op(t) + ' • ' + t.n + ' • ' + t.path).join(' / ')
}
function run() {
  stop();
  logVisible = false;
  rollback = '';
  attempt++;
  progress = 0;
  show('progress');
  timer = setInterval(() => {
    if (dialog.open) return;
    progress += 2;
    drawProgress();
    if (scene === 'failure' && attempt === 1 && progress >= 88) {
      fail('failure');
      return
    }
    if (progress === 100) complete()
  }, 100)
}
function fail(reason) {
  stop();
  rollback = reason;
  done = selected().map(
      t => ({
        n: t.n,
        path: t.path,
        outcome: 'Restored',
        notes: [
          t.v ? 'Original v' + t.v + ' kept.' : 'No installation left in this folder.',
          reason === 'cancel' ? 'Cancelled by user.' : 'Verification failed in the simulated batch.'
        ]
      }));
  show('failed')
}
function complete() {
  stop();
  done = selected().map(t => {
    let kind = op(t), rm = kind === 'Uninstall', notes = [],
        outcome = ({Install: 'Installed', Update: 'Updated', Uninstall: 'Removed', Repair: 'Repaired'})[kind];
    if (plugins.size) {
      t.plugins = new Set([...(t.plugins || []), ...plugins]);
      notes.push('Addons · ' + [...plugins].map(i => sample[i]).join(', '))
    }
    if (action === 'addons')
      return {
        n: t.n,
        path: t.path,
        outcome: 'Kept v' + t.v,
        notes: notes.concat('Core and settings unchanged.')
      };
    if (rm) {
      if (t.shared) notes.push('Shared ViceHook retained.');
      if (t.backup) {
        notes.push('Previous loader restored.');
        t.conflict = true;
        t.consent = false;
        t.backup = false
      }
      t.v = ''
    } else {
      if (t.v) notes.push('Previous v' + t.v + ' backed up.');
      if (t.consent && t.conflict) {
        notes.push('Original loader backed up.');
        t.backup = true;
        t.conflict = false;
        t.consent = false
      }
      t.v = version;
      t.updates = updates;
      t.autoAddons = autoAddons;
      notes.push(
          'v' + version + ' · Kerosene and ViceHook verified.',
          'Update checks ' + (updates ? 'on' : 'off') + ' · Automatic Workshop addon updates ' +
              (autoAddons ? 'on' : 'off') + '.')
    }
    t.damaged = false;
    notes.push('Personal data preserved.');
    return {
      n: t.n, path: t.path, outcome, notes
    }
  });
  stack = [];
  show('finish')
}
function cancel() {
  if (screen === 'closed') return;
  const active = screen === 'progress';
  modal(
      active ? 'Cancel this operation?' : 'Close setup?',
      '<p class="lead">' +
          (active ? 'Setup will undo the simulated changes to all selected folders.' :
                    'Your completed simulations will stay here until you reset or reload the preview.') +
          '</p>',
      btn('dismiss', active ? 'Continue' : 'Stay', 'secondary') +
          btn('leave', active ? 'Cancel & roll back' : 'Close setup', 'primary'))
}
function act(str) {
  const [a, b] = str.split(':'), t = targets[+b];
  if (dialog.open && !['pick'].includes(a)) dialog.close();
  switch (a) {
    case 'dismiss':
      break;
    case 'scenarios':
      if (screen === 'progress') {
        cancel();
        return
      }
      modal(
          'Preview scenarios',
          '<p class="lead">Choose a starting point. This resets the simulation and uses sample folders only.</p><div class="dialoggrid">' +
              scenarios
                  .map(
                      ([s, i, name, sub]) =>
                          btn('scene:' + s,
                              ic(i) + '<span><strong>' + name + '</strong><br><span class="muted">' + sub +
                                  '</span></span>',
                              scene === s ? 'chosen' : ''))
                  .join('') +
              '</div>');
      break;
    case 'reset':
      init();
      break;
    case 'scene':
      init(b);
      break;
    case 'help':
      modal(
          'About this preview',
          '<p class="lead">Try the Windows setup flow for Kerosene v' + version +
              '. Every scan, update and file operation is simulated in memory. No access to your game or folders is needed.</p>' +
              info(
                  'Use Scenarios to try error recovery or maintenance. Tab moves between controls, Enter selects and Escape goes back.') +
              '<p class="lead">' + link('https://kerosene.gg/docs/#install', 'Installation guide') + ' · ' +
              link('https://github.com/ACDevkit/Kerosene', 'Kerosene on GitHub') +
              '</p><p class="muted">Unofficial design preview. Kerosene artwork © 2026 ACDevkit and contributors.</p>',
          btn('controls', 'View controls', 'secondary') + btn('dismiss', 'Done', 'primary'));
      break;
    case 'controls':
      controls();
      break;
    case 'cancel':
      cancel();
      break;
    case 'leave':
      if (screen === 'progress')
        fail('cancel');
      else {
        stop();
        show('closed')
      }
      break;
    case 'begin':
      start('setup');
      break;
    case 'manage':
      go('manage');
      break;
    case 'options':
      if (action === 'remove') {
        go('review');
        break
      }
      if (!plugins.size && selected()[0]?.updates !== undefined) {
        updates = selected()[0].updates;
        autoAddons = selected()[0].autoAddons
      }
      go('options');
      break;
    case 'folders':
      modal(
          'Choose a sample folder',
          '<p class="lead">These are fictional examples of extracted addon folders.</p><div class="stack">' +
              sample
                  .map(
                      (n, i) =>
                          row('plugin:' + i, 'folder', n,
                              plugins.has(i) ? 'Already selected' :
                                               'Addons\\' + n + '\\' + n.replaceAll(' ', '') + '.asi'))
                  .join('') +
              '</div>',
          btn('dismiss', 'Done', 'secondary'));
      break;
    case 'plugin':
      plugins.add(+b);
      trust = false;
      render();
      break;
    case 'nearby':
      plugins.add(0);
      plugins.add(1);
      trust = false;
      render();
      break;
    case 'drop':
      plugins.delete(+b);
      trust = false;
      render();
      break;
    case 'back':
      back();
      break;
    case 'home':
      home();
      break;
    case 'tab':
      tab = +b;
      render();
      document.querySelector('.tabs .active').focus();
      break;
    case 'locate':
      go('select');
      scan();
      break;
    case 'rescan':
      scan();
      break;
    case 'browse':
      browse();
      break;
    case 'pick':
      pick();
      break;
    case 'review':
      if (sel.size && (action !== 'addons' || plugins.size)) go('review');
      break;
    case 'resolve':
      resolve(t, b);
      break;
    case 'skip':
      sel.delete(t);
      if (!sel.size)
        back();
      else
        render();
      break;
    case 'fix':
      if (t.running)
        t.running = false;
      else if (t.locked)
        t.locked = false;
      else
        t.consent = true;
      render();
      break;
    case 'files':
      describe(t);
      break;
    case 'confirm':
      if (selected().some(isBad) || !sel.size || (plugins.size && !trust)) break;
      if (action === 'remove')
        modal(
            'Uninstall Kerosene?',
            '<p class="lead">Remove Kerosene from ' + selected().map(t => t.n).join(', ') +
                '? Personal data and shared mods will be kept.</p>',
            btn('dismiss', 'Go back', 'secondary') + btn('run', 'Uninstall', 'primary'));
      else
        run();
      break;
    case 'run':
      run();
      break;
    case 'details':
      logVisible = !logVisible;
      document.querySelector('[data-a=details]').textContent = logVisible ? 'Hide details' : 'Show details';
      drawProgress();
      if (logVisible) $('content').scrollTop = $('content').scrollHeight;
      break;
    case 'log':
      report();
      break;
    case 'retry':
      run();
      break;
    case 'finish':
      show('closed');
      break;
    case 'task':
      if (b === 'update' && !installed().some(x => x.v !== version)) {
        act('updates');
        break
      }
      start(b);
      break;
    case 'inventory':
      modal(
          'Installed versions',
          '<div class="lines">' +
              installed()
                  .map(
                      t => line(
                          t.n + '<p class="muted">' + esc(t.path) + '</p>', t.v,
                          t.damaged ? 'warn' : 'circle', t.damaged ? 'amber' : 'ok'))
                  .join('') +
              '</div>',
          btn('dismiss', 'Done', 'primary'));
      break;
    case 'updates': {
      const update = installed().filter(t => t.v !== version);
      modal(
          update.length ? 'Update available' : 'You’re up to date',
          '<p class="lead">The simulated release catalogue lists v' + version +
              ' as the latest version. No connection is required.</p>' +
              (update.length ? '<div class="lines">' +
                       update.map(t => line(t.n, t.v + ' → ' + version, 'update')).join('') + '</div>' :
                               ''),
          btn('dismiss', 'Close', 'secondary') +
              (update.length ? btn('task:update', 'Review update', 'primary') : ''));
      break
    }
  }
}
document.addEventListener('click', e => {
  const a = e.target.closest('button[data-a]');
  if (a && !a.disabled) act(a.dataset.a)
});
document.addEventListener('change', e => {
  const el = e.target;
  if (el.id === 'terms') {
    terms = el.checked;
    document.querySelector('[data-a=locate]').disabled = !terms
  }
  if (el.id === 'updates') updates = el.checked;
  if (el.id === 'autoAddons') autoAddons = el.checked;
  if (el.id === 'trust') {
    trust = el.checked;
    document.querySelector('[data-a=confirm]').disabled = !trust || selected().some(isBad)
  }
  if (el.id === 'em') $('path').value = folder(el.value);
  if (el.hasAttribute('data-index')) {
    const t = targets[+el.dataset.index];
    if (el.checked)
      sel.add(t);
    else
      sel.delete(t);
    $('count').textContent = sel.size + ' selected';
    document.querySelector('[data-a=options]').disabled = !sel.size
  }
});
document.addEventListener('keydown', e => {
  if (dialog.open) {
    if (e.key === 'Enter' && e.target.id === 'path') {
      e.preventDefault();
      pick()
    }
    return
  }
  if (e.key === 'Escape') {
    e.preventDefault();
    if (stack.length && !['progress', 'failed', 'closed'].includes(screen))
      back();
    else
      cancel()
  }
  if (e.key === 'Enter' && !e.target.closest('button,a,input,select,pre') && !e.repeat) {
    e.preventDefault();
    document.querySelector('footer .primary:enabled')?.click()
  }
});
init();
