const {chromium} = require('playwright'), path = require('path'), {pathToFileURL} = require('url'),
      assert = require('assert');
process.chdir(path.resolve(__dirname, '../../dist'));
(async () => {
  let b = await chromium.launch(
      {channel: 'msedge', headless: true, args: ['--no-first-run', '--disable-background-networking']});
  try {
    const errors = [], requests = [];
    const p = await b.newPage({viewport: {width: 1400, height: 900}, offline: true, reducedMotion: 'reduce'});
    p.on('pageerror', e => errors.push(e));
    p.on('request', r => {
      if (/^https?:/.test(r.url())) requests.push(r.url())
    });
    p.setDefaultTimeout(2800);
    await p.goto(pathToFileURL(path.resolve('Kerosene-Setup.html')).href);
    await p.clock.install();
    const wait = ms => p.clock.runFor(ms), loc = a => p.locator('[data-a="' + a + '"]:visible').last(),
          click = async (...aa) => {
            for (let a of aa) await loc(a).click()
          }, see = async s => {
            assert((await p.locator('body').innerText()).includes(s), s + ' missing')
          };
    async function snap(name) {
      let dims = await p.evaluate(
          () =>
              [document.body.scrollWidth - innerWidth,
               document.querySelector('#content').scrollHeight -
                   document.querySelector('#content').clientHeight]);
      console.log(name, ...dims);
      assert(dims[0] <= 0);
      await p.screenshot({path: name + '.png', fullPage: true})
    }
    const go = async () => {
      await p.check('#terms');
      await click('locate');
      await wait(930);
      const choices = await p.locator('[data-index]').all();
      if (choices.length > 1) assert(await loc('options').isDisabled());
      for (const box of choices) await box.check()
    }, scenario = async s => click('scenarios', 'scene:' + s), complete = async () => {
      await wait(5200);
      await see('View report')
    };
    const preferences = async (updates, workshop) => {
      const values = await p.locator('#updates, #autoAddons').evaluateAll(
          boxes => boxes.map(box => box.indeterminate ? null : box.checked));
      assert.deepStrictEqual(values, [updates, workshop])
    };
    const step = async label => assert((await p.locator('#steps').textContent()).includes(label));
    assert.equal(await p.locator('[data-a="begin"]').count(), 1);
    assert.equal(await p.locator('#steps .bars').count(), 0);
    await click('guide', 'dismiss', 'manage');
    await see('No Kerosene copies found');
    await click('back', 'task:addons');
    await see('No Kerosene copies found');
    await click('begin', 'back');
    await see('No Kerosene copies found');
    await click('back');
    await scenario('addons');
    await step('Step 1 of 4');
    await click('options');
    assert(await loc('review').isDisabled());
    await click('nearby', 'drop:0', 'folders', 'plugin:2');
    await snap('addons-only');
    await click('review');
    assert(await loc('confirm').isDisabled());
    await p.check('#trust');
    await click('files:0');
    await see('Keep Kerosene v0.13.1-alpha');
    await click('dismiss', 'confirm');
    await complete();
    await step('Step 4 of 4');
    await click('log');
    await see('Core and settings unchanged.');
    await click('dismiss', 'reset');
    await click('begin');
    await go();
    await click('options', 'nearby');
    await p.uncheck('#updates');
    await p.check('#autoAddons');
    await snap('bundle');
    await click('review');
    await see('Update checks off');
    await see('Automatic Workshop addon updates on');
    await p.check('#trust');
    await click('confirm');
    await complete();
    await click('log');
    await see('Photo Tools');
    await click('dismiss', 'reset');
    console.log('addon-only + bundled install ok');
    await snap('welcome');
    await click('begin');
    await snap('terms');
    assert(await loc('locate').isDisabled());
    await click('tab:1', 'tab:2', 'tab:0');
    await go();
    await snap('targets');
    await click('options', 'review');
    await snap('review');
    await click('files:0', 'dismiss', 'confirm');
    await wait(1350);
    await snap('installing');
    await click('details');
    await complete();
    await snap('finished');
    await click('log', 'dismiss', 'controls', 'dismiss', 'finish', 'home');
    await see('Manage Kerosene');
    await click('updates', 'dismiss');
    await click('task:repair');
    await go();
    await click('options');
    await preferences(true, false);
    await p.uncheck('#updates');
    await p.check('#autoAddons');
    await click('back', 'options');
    await preferences(false, true);
    await click('review');
    await see('Update checks off');
    await see('Automatic Workshop addon updates on');
    await click('back', 'back');
    await p.uncheck('[data-index="1"]');
    await click('options');
    await preferences(false, true);
    console.log('install + finish ok');
    await scenario('maintenance');
    await snap('manage');
    await click('inventory', 'dismiss', 'updates', 'task:update');
    await go();
    assert.equal(await p.locator('[data-index]').count(), 1);
    await see('D:\\Games\\LARP');
    await click('options', 'review', 'confirm');
    await see('Updating Kerosene');
    await complete();
    await see('Updated');
    await click('home', 'task:repair');
    await go();
    await click('options', 'review', 'confirm');
    await see('Repairing Kerosene');
    await complete();
    await see('Repaired');
    await click('home', 'task:add');
    await go();
    await click('options', 'review', 'confirm');
    await complete();
    await see('F6');
    await click('home', 'task:remove');
    await step('Step 1 of 3');
    assert(await loc('options').isDisabled());
    for (const box of await p.locator('[data-index]').all()) await box.check();
    await click('options', 'confirm');
    await see('D:\\Games\\Darner');
    await click('run');
    await complete();
    await see('Kerosene removed');
    await click('log');
    await see('Shared ViceHook retained');
    await click('dismiss', 'home');
    console.log('maintenance all ok');
    await scenario('none');
    await click('begin');
    await go();
    await see('No emulators found');
    assert(await loc('options').isDisabled());
    await click('browse');
    await p.fill('#path', 'unusable');
    await click('pick');
    await see('full example');
    await p.selectOption('#em', 'Nerr');
    await click('pick', 'options', 'review', 'confirm');
    await complete();
    await see('F5');
    await scenario('open');
    await click('begin');
    await go();
    await p.uncheck('[data-index="1"]');
    await click('options', 'review', 'resolve:0', 'skip:0');
    await see('Select at least one location');
    assert(await loc('options').isDisabled());
    for (const s of ['open', 'locked', 'conflict']) {
      await scenario(s);
      await click('begin');
      await go();
      await click('options', 'review');
      assert(await loc('confirm').isDisabled());
      await click(s === 'open' ? 'resolve:0' : 'resolve:1');
      if (s === 'conflict') await snap('conflict');
      await click(s === 'open' ? 'fix:0' : 'fix:1', 'confirm');
      await complete();
      console.log(s, 'pass')
    }
    await scenario('failure');
    await click('begin');
    await go();
    await click('options', 'review', 'confirm');
    await wait(4800);
    await see('Changes rolled back');
    await click('retry');
    await complete();
    await scenario('mixed');
    await click('begin');
    await go();
    await click('options');
    await preferences(null, null);
    await click('review');
    await see('Update checks on');
    await see('Update checks off');
    await see('Apply changes');
    await click('confirm', 'cancel', 'leave', 'back', 'back');
    await see('0.13.1-alpha');
    console.log('rollback ok');
    await scenario('mixed');
    await click('begin');
    await go();
    await click('options', 'review', 'confirm');
    await complete();
    await click('log');
    const report = await p.locator('#dialog .line').allTextContents();
    assert(report[0].includes('Update checks off · Automatic Workshop addon updates on'));
    assert(report[1].includes('Update checks on · Automatic Workshop addon updates off'));
    await click('dismiss', 'home', 'task:repair');
    await go();
    await click('options');
    await preferences(null, null);
    await p.click('#updates');
    await preferences(true, null);
    await click('back');
    await p.uncheck('[data-index="1"]');
    await click('options');
    await preferences(true, true);
    await click('back');
    await p.uncheck('[data-index="0"]');
    await p.check('[data-index="1"]');
    await click('options');
    await preferences(true, false);
    console.log('mixed update choices preserved per location');
    await p.setViewportSize({width: 390, height: 844});
    await click('reset');
    await snap('mobile');
    await click('scenarios');
    await snap('options');
    await click('scene:mixed', 'begin');
    await go();
    await snap('phone-locations');
    await click('options', 'review', 'confirm');
    await complete();
    await snap('phone-done');
    await p.setViewportSize({width: 1280, height: 720});
    await click('reset');
    await snap('compact');
    await p.setViewportSize({width: 800, height: 680});
    await snap('tablet');
    console.log('Page errors', errors, 'external requests', requests);
    assert.equal(errors.length + requests.length, 0);
  } finally {
    await b.close()
  }
})().catch(e => {
  console.error(e);
  process.exitCode = 1
})
