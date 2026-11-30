// Monta as artes do instalador a partir do ícone gerado pelo Codex (geradas/icone-a.png):
//  - navecast-1024.png (fundo branco recortado, transparente)
//  - navecast.ico (16..256)
//  - lateral.png (imagem da esquerda do instalador) e canto.png (imagem pequena do topo)
// Uso: node instalador/arte/montar-arte.cjs [icone-a]
let pw;
try { pw = require("playwright"); } catch (e) { pw = require("C:/CLAUDE POSTAGEM/node_modules/playwright"); }
const fs = require("fs");
const path = require("path");
const AQUI = __dirname;
const nome = process.argv[2] || "icone-a";
const logo = "data:image/png;base64," + fs.readFileSync(path.join(AQUI, "refs", "logo-nave.png")).toString("base64");

(async () => {
	const b = await pw.chromium.launch({ executablePath: "C:/Program Files/Google/Chrome/Application/chrome.exe" });
	const p = await b.newPage();
	const fonte = "data:image/png;base64," + fs.readFileSync(path.join(AQUI, "geradas", nome + ".png")).toString("base64");
	// 1) recorte do fundo branco (preenchimento a partir das bordas) + recorte justo no quadrado
	const r = await p.evaluate(async (src) => {
		const img = new Image();
		img.src = src;
		await img.decode();
		const W = img.width, H = img.height;
		const c = document.createElement("canvas");
		c.width = W; c.height = H;
		const g = c.getContext("2d");
		g.drawImage(img, 0, 0);
		const d = g.getImageData(0, 0, W, H);
		const px = d.data;
		const fora = new Uint8Array(W * H);
		const fila = [];
		const claro = (i) => px[i * 4] > 200 && px[i * 4 + 1] > 200 && px[i * 4 + 2] > 200;
		for (let x = 0; x < W; x++) { fila.push(x, (H - 1) * W + x); }
		for (let y = 0; y < H; y++) { fila.push(y * W, y * W + W - 1); }
		while (fila.length) {
			const i = fila.pop();
			if (fora[i] || !claro(i)) continue;
			fora[i] = 1;
			const x = i % W, y = (i / W) | 0;
			if (x > 0) fila.push(i - 1);
			if (x < W - 1) fila.push(i + 1);
			if (y > 0) fila.push(i - W);
			if (y < H - 1) fila.push(i + W);
		}
		// faixa de transição (brilho verde misturado com o branco): até 6 px do lado de fora
		const dist = new Int16Array(W * H).fill(99);
		let borda = [];
		for (let i = 0; i < W * H; i++) if (fora[i]) { dist[i] = 0; borda.push(i); }
		for (let k = 1; k <= 6; k++) {
			const prox = [];
			for (const i of borda) {
				const x = i % W, y = (i / W) | 0;
				for (const j of [x > 0 ? i - 1 : -1, x < W - 1 ? i + 1 : -1, y > 0 ? i - W : -1, y < H - 1 ? i + W : -1]) {
					if (j >= 0 && dist[j] === 99) { dist[j] = k; prox.push(j); }
				}
			}
			borda = prox;
		}
		let x0 = W, y0 = H, x1 = 0, y1 = 0;
		for (let i = 0; i < W * H; i++) {
			const o = i * 4;
			if (dist[i] <= 6) {
				// quanto "branco" sobra: alfa pela distância do branco (o canal vermelho do verde da Nave é baixo)
				const R = px[o], G = px[o + 1], B = px[o + 2];
				const a = Math.max(0, Math.min(1, (255 - Math.min(R, B)) / 224));
				if (a < 0.02) { px[o + 3] = 0; continue; }
				px[o] = Math.round(Math.max(0, Math.min(255, (R - 255 * (1 - a)) / a)));
				px[o + 1] = Math.round(Math.max(0, Math.min(255, (G - 255 * (1 - a)) / a)));
				px[o + 2] = Math.round(Math.max(0, Math.min(255, (B - 255 * (1 - a)) / a)));
				px[o + 3] = Math.round(a * 255);
			}
			if (px[o + 3] > 40) {
				const x = i % W, y = (i / W) | 0;
				if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
			}
		}
		g.putImageData(d, 0, 0);
		const lado = Math.max(x1 - x0, y1 - y0) + 1;
		const m = Math.round(lado * 0.02);
		const q = document.createElement("canvas");
		q.width = q.height = 1024;
		const gq = q.getContext("2d");
		gq.imageSmoothingQuality = "high";
		const cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, L = lado + 2 * m;
		gq.drawImage(c, cx - L / 2, cy - L / 2, L, L, 0, 0, 1024, 1024);
		window.__icone = q;
		return { W, H, caixa: [x0, y0, x1, y1] };
	}, fonte);
	console.log("recorte", JSON.stringify(r));
	const tamanhos = [256, 128, 96, 64, 48, 40, 32, 24, 20, 16];
	const pngs = await p.evaluate((tamanhos) => {
		const fora = {};
		// reduz em etapas (meia em meia) para ficar nítido nos tamanhos pequenos
		const reduzir = (orig, alvo) => {
			let atual = orig;
			while (atual.width / 2 >= alvo) {
				const n = document.createElement("canvas");
				n.width = n.height = atual.width / 2;
				const g = n.getContext("2d");
				g.imageSmoothingQuality = "high";
				g.drawImage(atual, 0, 0, n.width, n.height);
				atual = n;
			}
			const f = document.createElement("canvas");
			f.width = f.height = alvo;
			const g = f.getContext("2d");
			g.imageSmoothingQuality = "high";
			g.drawImage(atual, 0, 0, alvo, alvo);
			return f.toDataURL("image/png");
		};
		fora[1024] = window.__icone.toDataURL("image/png");
		for (const t of tamanhos) fora[t] = reduzir(window.__icone, t);
		return fora;
	}, tamanhos);
	const buf = (u) => Buffer.from(u.split(",")[1], "base64");
	fs.writeFileSync(path.join(AQUI, "navecast-1024.png"), buf(pngs[1024]));
	fs.writeFileSync(path.join(AQUI, "navecast-256.png"), buf(pngs[256]));
	// ICO com imagens PNG dentro (Windows Vista em diante)
	const imgs = tamanhos.map((t) => ({ t, d: buf(pngs[t]) }));
	const cab = Buffer.alloc(6 + 16 * imgs.length);
	cab.writeUInt16LE(0, 0); cab.writeUInt16LE(1, 2); cab.writeUInt16LE(imgs.length, 4);
	let off = cab.length;
	imgs.forEach((im, k) => {
		const o = 6 + 16 * k;
		cab.writeUInt8(im.t >= 256 ? 0 : im.t, o);
		cab.writeUInt8(im.t >= 256 ? 0 : im.t, o + 1);
		cab.writeUInt8(0, o + 2); cab.writeUInt8(0, o + 3);
		cab.writeUInt16LE(1, o + 4); cab.writeUInt16LE(32, o + 6);
		cab.writeUInt32LE(im.d.length, o + 8); cab.writeUInt32LE(off, o + 12);
		off += im.d.length;
	});
	fs.writeFileSync(path.join(AQUI, "navecast.ico"), Buffer.concat([cab, ...imgs.map((i) => i.d)]));

	// 2) artes do instalador (HTML -> PNG)
	const icone = pngs[256];
	const lateral = `<html><body style="margin:0"><div id=a style="width:410px;height:797px;position:relative;overflow:hidden;
		background:radial-gradient(120% 70% at 50% 30%,#0f3526 0%,#07130e 60%,#040b08 100%);font-family:'Segoe UI',sans-serif;color:#eafff6">
		<div style="position:absolute;inset:0;background:repeating-linear-gradient(135deg,rgba(31,255,169,.035) 0 2px,transparent 2px 26px)"></div>
		<div style="position:absolute;left:-120px;top:120px;width:650px;height:650px;border-radius:50%;border:2px solid rgba(31,255,169,.10)"></div>
		<div style="position:absolute;left:-60px;top:180px;width:530px;height:530px;border-radius:50%;border:2px solid rgba(31,255,169,.07)"></div>
		<img src="${icone}" style="position:absolute;left:85px;top:150px;width:240px;height:240px;filter:drop-shadow(0 0 40px rgba(31,255,169,.35))">
		<div style="position:absolute;left:0;right:0;top:420px;text-align:center;font-size:46px;font-weight:800;letter-spacing:-1px">NaveCast</div>
		<div style="position:absolute;left:0;right:0;top:478px;text-align:center;font-size:26px;font-weight:600;color:#1fffa9;letter-spacing:6px">STUDIO</div>
		<div style="position:absolute;left:60px;right:60px;top:548px;height:2px;background:linear-gradient(90deg,transparent,#1fffa9,transparent);opacity:.6"></div>
		<div style="position:absolute;left:0;right:0;top:572px;text-align:center;font-size:19px;color:#a9cfc0;line-height:1.45">Seu estúdio virtual de podcast<br>direto no OBS</div>
		<img src="${logo}" style="position:absolute;left:173px;bottom:48px;width:64px;height:64px;opacity:.95">
		<div style="position:absolute;left:0;right:0;bottom:22px;text-align:center;font-size:15px;color:#7fa898;letter-spacing:2px">ESTÚDIOS NAVE</div>
	</div></body></html>`;
	await p.setViewportSize({ width: 410, height: 797 });
	await p.setContent(lateral);
	await p.waitForTimeout(300);
	await p.locator("#a").screenshot({ path: path.join(AQUI, "lateral.png") });
	const canto = `<html><body style="margin:0;background:transparent"><div id=a style="width:138px;height:140px;display:flex;align-items:center;justify-content:center">
		<img src="${icone}" style="width:124px;height:124px"></div></body></html>`;
	await p.setViewportSize({ width: 138, height: 140 });
	await p.setContent(canto);
	await p.locator("#a").screenshot({ path: path.join(AQUI, "canto.png"), omitBackground: true });
	await b.close();
	console.log("ok: navecast.ico, navecast-1024.png, lateral.png, canto.png");
})();
