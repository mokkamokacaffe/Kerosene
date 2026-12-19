const fs = require('node:fs'), path = require('node:path'), sharp = require('sharp');
const {chromium} = require('playwright');
const {pathToFileURL} = require('node:url');
const root = path.resolve(__dirname, '../..');
const out = path.join(root, 'dist');
const get = (file, dir = __dirname) => fs.readFileSync(path.join(dir, file), 'utf8');

(async () => {
  fs.mkdirSync(out, {recursive: true});
  const icon = await sharp(path.join(root, 'art/kerosene-icon-transparent-trimmed.png'))
                   .resize(64, 64, {fit: 'contain', background: '#00000000'})
                   .png()
                   .toBuffer();
  const header = Buffer.alloc(22);
  header.writeUInt16LE(1, 2);
  header.writeUInt16LE(1, 4);
  header[6] = header[7] = 64;
  header.writeUInt16LE(1, 10);
  header.writeUInt16LE(32, 12);
  header.writeUInt32LE(icon.length, 14);
  header.writeUInt32LE(22, 18);
  fs.writeFileSync(path.join(out, 'app.ico'), Buffer.concat([header, icon]));
  fs.writeFileSync(path.join(out, 'icon.png'), icon);
  const vars = {
    ICON: icon.toString('base64'),
    LOGO: fs.readFileSync(path.join(root, 'data/banner.png')).toString('base64'),
    STYLE: get('style.css'),
    ART: get('art.js'),
    APP: get('app.js') + '\n' + get('flow.js'),
    DOCS:
        JSON.stringify(['LICENSE', 'sdk/vicehook/LICENSE', 'release/THIRD-PARTY.txt'].map(f => get(f, root)))
            .replaceAll('<', '\\u003c')
  };
  const html = get('shell.html').replace(/%%(\w+)%%/g, (_, k) => vars[k]);
  const file = path.join(out, 'Kerosene-Setup.html');
  fs.writeFileSync(file, html);
  const browser =
      await chromium.launch({channel: 'msedge', headless: true, args: ['--disable-background-networking']});
  try {
    const page = await browser.newPage({offline: true});
    const errors = [];
    page.on('pageerror', e => errors.push(e));
    await page.goto(pathToFileURL(file).href);
    if (errors.length) throw errors[0];
    const png = await page.evaluate(() => document.querySelector('#bay').toDataURL().split(',')[1]);
    await sharp(Buffer.from(png, 'base64')).resize(760).png().toFile(path.join(out, 'bay.png'));
    console.log('Packaged offline preview and desktop artwork in dist');
  } finally {
    await browser.close();
  }
})().catch(e => {
  console.error(e);
  process.exitCode = 1
});
