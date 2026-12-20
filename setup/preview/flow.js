function scan() {
  stop();
  scanning = true;
  render();
  timer = setTimeout(() => {
    scanning = false;
    render();
    $('announcer').textContent = eligible().length + ' example locations found.'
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
                      targetLabel(t, t.outcome) + t.notes.map(s => '<div class="muted">' + s + '</div>').join(''),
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
          '</select></label><label class="field">Example folder<input id="path" type="text" autocomplete="off" maxlength="225" spellcheck="false" aria-describedby="err"></label><div id="err" role="alert" class="muted bad"></div>' +
          info(
              'You can use the suggested path. It represents the folder containing your emulator.'),
      btn('dismiss', 'Cancel') + btn('pick', 'Use folder', 'primary'))
  $('em').value = names.find(n => !targets.some(t => t.n === n)) || 'LARP';
  $('path').value = folder($('em').value)
}
function pick() {
  const n = $('em').value, p = $('path').value.trim().replaceAll('/', '\\').replace(/\\+$/, '');
  const match = targets.find(t => t.path.toLowerCase() === p.toLowerCase());
  const invalid = message => {
    $('err').textContent = message;
    $('path').setAttribute('aria-invalid', 'true');
    $('path').focus()
  };
  if (!/^[a-z]:\\[^:*?"<>|]+$/i.test(p) || p.split('\\').some(z => z === '..' || z === '.' || !z) ||
      /[.]exe$/i.test(p)) {
    return invalid('Use a full example folder such as ' + folder(n) + '.')
  }
  if (match) {
    return invalid('That folder already belongs to ' + match.n + '. Try another location.')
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
  const sub = pack(t.n) === 'VIctory / Darner' ? 'Configured mods folder' :
      t.n === 'MiniXS'                         ? '%LOCALAPPDATA%\\larp\\mods' :
      t.n === 'SHADDER'                        ? 'engine\\mods' :
      t.n === 'Nerr'                           ? 'Runtime mods folder' :
                                                 'mods';
  const path = '<p class="lead path">' + esc(t.path) + '</p>';
  const addons = [...plugins].map(i => line(sample[i].replaceAll(' ', '') + '.asi', 'Add', 'layers')).join('');
  if (action === 'addons') {
    modal(
        t.n + ' · Addons only',
        path + '<p class="lead">Keep Kerosene v' + t.v + ' and all settings.</p><div class="lines">' +
            line('Mod location', sub, 'folder', 'muted') + addons +
            '</div>',
        btn('dismiss', 'Done', 'primary'));
    return
  }
  const rm = action === 'remove';
  const loader = ['VODKA', 'VODKA-RDNA'].includes(t.n) ? 'Beside ' + t.n + '’s executable' :
      t.n === 'Nerr'                                   ? 'Runtime folder' :
      pack(t.n) === 'LARP' && !['MiniXS', 'SHADDER', 'LARP-More-Better'].includes(t.n) ? 'bin folder' :
                                                                                         'No separate loader';
  modal(
      t.n + ' · ' + op(t),
      path + '<div class="lines">' +
          line('Package family', pack(t.n), 'layers', 'muted') +
          line('Mod location', sub, 'folder', 'muted') + line('Kerosene.asi', rm ? 'Remove' : version) +
          line(
              'ViceHook.dll',
              rm ? (t.shared ? 'Keep shared copy' : 'Keep if shared') : 'Verify and include') +
          line(
              'Loader', rm ? (t.backup ? 'Restore backup' : 'Keep unrelated files') : loader, 'info',
              'muted') +
          addons + line('Saves and personal data', 'Keep') + '</div>' +
          (rm ? '' : '<p class="muted">' + updateSummary(preferences(t)) + '.</p>') +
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
      '<p class="muted path">' + esc(t.path) + '</p><p class="lead">' +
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
  const verb = taskVerb();
  const core = verb === 'Repair' ? 'Repairing Kerosene' :
      verb === 'Update' ? 'Updating Kerosene' :
      verb === 'Install' ? 'Installing Kerosene' : 'Applying changes';
  return action === 'addons' ?
      [
        'Checking installation folders', 'Checking plugin paths', 'Backing up existing files',
        'Adding selected plugins', 'Verifying addon files'
      ] :
      action === 'remove' ?
      [
        'Checking installed files', 'Keeping saves and settings', 'Removing Kerosene',
        selected().some(t => t.backup) ? 'Restoring previous loaders' : 'Checking shared files',
        'Verifying removal'
      ] :
      [
        verb === 'Repair' ? 'Checking for missing files' : verb === 'Update' ? 'Comparing versions' :
                                                                         'Checking installation folders',
        'Backing up existing files', 'Checking ViceHook',
        core + (plugins.size ? ' and adding plugins' : ''), 'Verifying installed files'
      ]
}
function renderProgress() {
  panel(
      'In progress',
      heading(
          ({
            Uninstall: 'Uninstalling Kerosene',
            'Install addons': 'Installing addons',
            Repair: 'Repairing Kerosene',
            Update: 'Updating Kerosene',
            Install: 'Installing Kerosene'
          })[taskVerb()] || 'Applying changes',
          'Simulating changes for ' + sel.size + ' location' + (sel.size === 1 ? '' : 's') + '.') +
          '<div class="h" style="margin-top:22px"><strong id="phase"></strong><span id="pct"></span></div><div class="progress" id="progress" role="progressbar" aria-label="Operation progress" aria-valuemin="0" aria-valuemax="100"><div id="bar"></div></div><div id="stages" class="lines"></div><div id="details" class="muted" hidden></div>',
      btn('details', logVisible ? 'Hide details' : 'Show details') + space +
          btn('cancel', 'Cancel', 'secondary'));
  drawProgress()
}
function drawProgress() {
  let stage = Math.min(4, Math.floor(progress / 20)), fn = steps();
  $('pct').textContent = progress + '%';
  $('bar').style.width = progress + '%';
  $('progress').setAttribute('aria-valuenow', progress);
  $('progress').setAttribute('aria-valuetext', fn[stage] + ', ' + progress + '%');
  if ($('phase').textContent !== fn[stage]) {
    $('phase').textContent = fn[stage];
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
  }
  $('details').hidden = !logVisible;
  $('details').textContent =
      selected().map(t => t.n + ' · ' + plan(t) + ' · ' + t.path).join('\n')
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
        outcome: 'Added ' + plugins.size + ' addon' + (plugins.size === 1 ? '' : 's') + ' · Kept v' + t.v,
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
      Object.assign(t, preferences(t));
      outcome += ' · v' + t.v;
      notes.push(
          'v' + version + ' · Kerosene and ViceHook verified.',
          updateSummary(t) + '.')
    }
    t.damaged = false;
    notes.push('Personal data preserved.');
    return {
      n: t.n, path: t.path, kind, outcome, notes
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
    case 'guide':
      modal(
          'Before you start',
          '<p class="lead">Kerosene is a menu for GTA VI offline story mode. This preview only uses examples.</p>' +
              '<div class="lines">' +
              line('Start with <strong>Install Kerosene</strong>. Choose the emulator you use to launch the game.',
                   '', 'pc', 'muted') +
              line('Select one or more folders. Use <strong>Add folder</strong> if yours is missing.',
                   '', 'folder', 'muted') +
              line('Addons are optional. Review each location before confirming.', '', 'layers', 'muted') +
              '</div>' + info('Use Scenarios to try updates, repairs or recovery after an interruption.'),
          btn('dismiss', 'Got it', 'primary'));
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
      if (sel.size) go('options');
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
      if (!sel.size) {
        if (stack.at(-1) === 'options') stack.pop();
        back()
      } else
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
            '<p class="lead">Remove Kerosene from these sample folders? Your saves, settings and shared mods will be kept.</p>' +
                '<div class="lines">' + selected().map(t => line(targetLabel(t), '', 'folder', 'muted')).join('') + '</div>',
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
      if (b === 'addons' && !installed().length) {
        go('emptyAddons');
        break
      }
      if (b === 'update' && !installed().some(x => x.v === old)) {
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
                          targetLabel(t, t.damaged ? 'Missing files' : ''), 'v' + t.v,
                          t.damaged ? 'warn' : 'circle', t.damaged ? 'amber' : 'ok'))
                  .join('') +
              '</div>',
          btn('dismiss', 'Done', 'primary'));
      break;
    case 'updates': {
      const update = installed().filter(t => t.v === old);
      modal(
          update.length ? 'Update available' : 'You’re up to date',
          '<p class="lead">The simulated release catalogue lists v' + version +
              ' as the latest version. No connection is required.</p>' +
              (update.length ? '<div class="lines">' +
                       update.map(t => line(targetLabel(t, 'v' + t.v + ' → v' + version), '', 'update')).join('') + '</div>' :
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
  if (el.id === 'updates' || el.id === 'autoAddons') {
    for (const t of selected()) preferences(t)[el.id] = el.checked;
    $(el.id + 'Help').querySelector('strong').hidden = true;
    if ($('mixedHelp')) $('mixedHelp').hidden = setting('updates') !== null && setting('autoAddons') !== null
  }
  if (el.id === 'trust') {
    trust = el.checked;
    document.querySelector('[data-a=confirm]').disabled = !trust || selected().some(isBad)
  }
  if (el.id === 'em') {
    $('path').value = folder(el.value);
    $('path').removeAttribute('aria-invalid');
    $('err').textContent = ''
  }
  if (el.hasAttribute('data-index')) {
    const t = targets[+el.dataset.index];
    if (el.checked)
      sel.add(t);
    else
      sel.delete(t);
    $('count').textContent = locationCount();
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
    document.querySelector('footer .primary:enabled, .welcome [data-a="begin"]')?.click()
  }
});
init();
