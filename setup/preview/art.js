function paint() {
  const el = document.getElementById('bay'), c = el.getContext('2d');
  const W = 380, H = 636, S = 3;
  el.width = W * S;
  el.height = H * S;
  c.scale(S, S);
  let seed = 193629;
  const rand = () => ((seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296);
  function grad(y, y2, ...colors) {
    const g = c.createLinearGradient(0, y, 0, y2);
    colors.forEach((k, i) => g.addColorStop(i / (colors.length - 1), k));
    return g
  }
  function box(x, y, w, h, fill) {
    c.fillStyle = fill;
    c.fillRect(x, y, w, h)
  }
  function line(x, y, X, Y, stroke, w = 1) {
    c.strokeStyle = stroke;
    c.lineWidth = w;
    c.beginPath();
    c.moveTo(x, y);
    c.lineTo(X, Y);
    c.stroke()
  }
  function disk(x, y, r, color) {
    c.beginPath();
    c.arc(x, y, r, 0, 7);
    c.fillStyle = color;
    c.fill()
  }
  function glow(x, y, r, color) {
    const g = c.createRadialGradient(x, y, 0, x, y, r);
    g.addColorStop(0, color);
    g.addColorStop(1, 'transparent');
    disk(x, y, r, g)
  }
  box(0, 0, W, H, grad(0, 456, '#120d29', '#25103e', '#46165d', '#932274', '#eb3d74', '#ff805f', '#ffd480'));
  c.globalCompositeOperation = 'screen';
  glow(157, 294, 240, '#ee31656b');
  glow(198, 103, 164, '#b3396a50');
  c.globalCompositeOperation = 'source-over';
  for (let i = 0; i < 180; i++)
    disk(rand() * W, rand() * 289, .15 + rand() * .65, 'rgba(255,225,248,' + (rand() * .78) + ')');
  for (const [x, y] of [[260, 187], [80, 53], [337, 117], [130, 239], [166, 156], [44, 179], [317, 22]]) {
    line(x - 2, y, x + 2, y, '#ffdfeeae', .6);
    line(x, y - 3, x, y + 3, '#fff9', .6);
    disk(x, y, .8, 'white')
  }
  for (let i = 0; i < 35; i++) {
    let x = rand() * 380, y = 220 + rand() * 173, w = rand() * 126;
    box(x - w / 2, y, w, rand() * 1.1, '#ffd59233')
  }
  for (let i = 0; i < 12; i++) {
    let x = rand() * 430 - 30, y = 258 + rand() * 110, w = rand() * 112 + 37;
    c.fillStyle = rand() > .45 ? '#fb96a42b' : '#9a135520';
    c.beginPath();
    c.moveTo(x - w, y);
    for (let t = 0; t <= 1; t += .05)
      c.lineTo(x - w + 2 * w * t, y - Math.sin(t * 3.14) * (1 + rand() * .8) * 4);
    c.lineTo(x + w, y);
    c.fill()
  }
  c.globalCompositeOperation = 'screen';
  glow(191, 351, 155, '#ff8531ed');
  c.globalCompositeOperation = 'source-over';
  c.save();
  c.beginPath();
  c.arc(190, 353, 88, 0, 7);
  c.clip();
  const sun = grad(265, 436, '#fffbb1', '#ffdb6b', '#ff9959', '#ff5c63');
  box(100, 264, 180, 64, sun);
  for (let i = 0; i < 10; i++) box(100, 329 + i * 11, 180, 10 - i * .82, sun);
  c.restore();
  for (let [x, y, d] of [[151, 242, 5], [167, 236, 3], [179, 248, 4], [224, 263, 3]]) {
    c.strokeStyle = '#34102e';
    c.lineWidth = 1;
    c.beginPath();
    c.moveTo(x - d, y - 2);
    c.quadraticCurveTo(x - 2, y - 2, x, y);
    c.quadraticCurveTo(x + 1, y - 2, x + d, y - 2);
    c.stroke()
  }
  const horizon = 454;
  function tower(x, y, w, layer, k) {
    let side = w * (.15 + rand() * .32), right = x > 186, base = horizon - y;
    const fill = ['#aa365d', '#652055', '#32144a', '#190e32'][layer],
          shade = ['#932657', '#551955', '#251343', '#110b26'][layer];
    if (k % 3 == 1) {
      box(x + w * .15, y - 3, w * .7, 4, shade);
      box(x + w * .32, y - 6, w * .37, 4, shade)
    }
    if (k % 4 == 1) {
      line(x + w * .34, y - 18, x + w * .34, y, shade, .7);
      disk(x + w * .34, y - 18, .9, '#ffaf80')
    }
    box(x, y, w, base, fill);
    box(x + (right ? w - side : 0), y, side, base, shade);
    if (layer === 0) return;
    const lit = ['#ff7579', '#ffb473', '#f73883', '#9873ff', '#ffded6', '#be529b', '#ffeb9c', '#ff8bb2'];
    const edge = (right ? x : x + w - 1);
    box(edge, y, 1, base, '#ff736766');
    if (k % 4 === 0) {
      box(x, y, w, 1.6, '#fe5585');
      box(edge, y, 1.1, base, '#fc407e')
    }
    for (let yy = y + 4; yy < horizon - 3; yy += layer == 3 ? 4.2 : 3.5) {
      if (k % 5 === 0 && rand() > .5) {
        box(x + .4, yy, w - .8, .9, rand() > .4 ? '#f78794' : '#bf3a85');
        continue
      }
      for (let xx = x + 1; xx < x + w - 2; xx += 3) {
        if (rand() < .48) continue;
        box(xx, yy, 1.45, 1.45, lit[Math.floor(rand() * lit.length)] + (rand() > .5 ? 'cb' : '76'))
      }
    }
  }
  for (let l = 0; l < 3; l++) {
    let x = -3, k = 0;
    while (x < W) {
      let w = 5 + rand() * (8 + l * 6);
      let dist = Math.abs(x - 183) / 190;
      let h = 9 + rand() * (31 + dist * 50) + l * (19 * dist - 3);
      tower(x, horizon - h, w, l, k++);
      x += w + rand() * 3
    }
  }
  for (let [x, y, w, k] of [
           [49, 349, 24, 4], [73, 381, 22, 0], [84, 366, 14, 3], [103, 401, 23, 4], [254, 385, 21, 5],
           [271, 331, 23, 5], [278, 322, 10, 1], [298, 372, 23, 3], [321, 318, 33, 4], [328, 306, 18, 5],
           [351, 369, 27, 3]])
    tower(x, y, w, 3, k);
  for (let i = 0, x = 0; x < 380; i++) {
    let w = rand() * 22 + 9;
    tower(x, 426 + rand() * 21, w, 3, i);
    x += w + rand() * 4
  }
  box(0, horizon - 5, W, 7, '#17102d');
  for (let i = 0; i < 90; i++) {
    let x = rand() * W;
    disk(x, 450, .8, rand() > .4 ? '#ffc390' : '#fe4dd7');
    glow(x, 450, 4, '#ff997097')
  }
  box(0, horizon, W, H - horizon, grad(horizon, H, '#932761', '#561757', '#200d40', '#141028', '#100b1c'));
  for (let i = 0; i < 4300; i++) {
    let z = rand(), y = horizon + z * 163, x = rand() * 380;
    let m = Math.abs(190 - x) < (15 + z * 87) * rand();
    let color = m ? (rand() > .4 ? '#ffb053c9' : '#ff5070') :
                    (Math.cos(x * .18) + Math.sin(x * .23) > .8 ? '#ff699a92' :
                         rand() > .5                            ? '#160d39a8' :
                                                                  '#b53a9557');
    box(x, y, (1 + rand() * 9) * (z + .65), .3 + rand() * 1.4, color)
  }
  for (let i = 0; i < 19; i++) line(0, 454 + i * 4, 380, 454 + i * 4, '#0f0b351a', .6);
  // Wind-swept palm silhouettes.
  function palm(x, y, s, lean, ink) {
    c.save();
    c.translate(x, y);
    c.scale(s, s);
    c.fillStyle = ink;
    c.beginPath();
    c.moveTo(-3, 0);
    c.quadraticCurveTo(lean * .55, 120, lean - 14, 300);
    c.lineTo(lean + 13, 300);
    c.quadraticCurveTo(lean * .55 + 12, 120, 4, 0);
    c.fill();
    for (let j = 0; j < 20; j++) {
      let t = j / 20, tx = lean * t;
      line(tx - 3 - t * 5, t * 300, tx + 3 + t * 5, t * 300 + 3, ink, 2)
    }
    for (let j = 0; j < 20; j++) {
      let sign = (j % 2 ? -1 : 1), k = Math.floor(j / 2),
          dx = sign * (k < 2 ? 22 + rand() * 35 : 80 + rand() * 77) * (k > 7 ? .58 : 1),
          dy = -83 + 18 * k + rand() * 39;
      let up = 27 + rand() * 35;
      function p(t) {
        return [dx * t, dy * t - 4 * up * t * (1 - t)]
      }
      for (let i = 0; i < 53; i++) {
        let t = i / 53, [u, v] = p(t), [a, b] = p(t + .028);
        line(u, v, a, b, ink, 1.7 * (1 - t) + .42);
        let L = (Math.sin(t * 3.14) * .65 + .35) * (17 + rand() * 25) * (1 - t * .35);
        for (let f of [1, -1]) {
          let d = sign * (f > 0 ? L * .35 : -L * .14) + dx * .068, down = L * (f > 0 ? .9 : .55);
          c.fillStyle = ink;
          c.beginPath();
          c.moveTo(u, v);
          c.quadraticCurveTo(u + d * .65, v + down * .2, u + d, v + down);
          c.quadraticCurveTo(u + d * .56, v + down * .23, a, b);
          c.fill()
        }
      }
    }
    disk(0, 5, 10, ink);
    c.restore()
  }
  palm(337, 336, .55, 56, '#301038');
  palm(31, 336, .62, -22, '#2c0f3a');
  palm(365, 246, 1.04, 33, '#100b23');
  palm(38, 222, 1.11, -44, '#0d0a20');
  palm(92, 406, .45, -31, '#0d0920');
  palm(311, 439, .39, 35, '#0d0920');
  for (let x = 0; x < 380; x += 3) disk(x, 571 + Math.sin(x * .05) * 5, rand() * 10 + 4, '#100c20');
  box(0, 570, 380, 66, '#100c20');
  box(0, 471, 380, 165, grad(471, 610, '#0f0b1e00', '#110b2070', '#0f0a1cfa'));
  const pixels = c.getImageData(0, 0, W * S, H * S), a = pixels.data;
  for (let j = 0; j < a.length; j += 4) {
    const g = (rand() - .5) * 8;
    a[j] += g;
    a[j + 1] += g;
    a[j + 2] += g
  }
  c.putImageData(pixels, 0, 0);
}
paint();
