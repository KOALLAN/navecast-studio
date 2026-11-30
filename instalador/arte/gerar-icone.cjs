// Gera pelo Codex (image_gen) as propostas do ícone do NaveCast Studio.
// Uso: node instalador/arte/gerar-icone.cjs [a b ...]   (sem nomes = todas as que ainda não existem)
// Saída: instalador/arte/geradas/icone-<v>.png (+ .log.txt)
const fs = require("fs");
const path = require("path");
const { spawn } = require("child_process");

const AQUI = __dirname;
const SAIDA = path.join(AQUI, "geradas");
const REFS = [path.join(AQUI, "refs", "icone-nave.png"), path.join(AQUI, "refs", "logo-nave.png")];

const BASE =
	"FORMAT: one SQUARE 1:1 image, 1024x1024. It is a desktop APP ICON for a Windows program called NaveCast Studio " +
	"(a podcast / live streaming studio that works with OBS). It will be shown as small as 16x16 and 32x32 pixels, so: " +
	"bold, simple, few shapes, very high contrast, readable silhouette.\n" +
	"SHAPE: a rounded square app tile (corner radius about 22% of the side) that fills about 92% of the canvas, centered. " +
	"Outside the tile: perfectly flat solid pure white (#ffffff) background (it will be cut out automatically), no shadow outside the tile.\n" +
	"TILE: very dark near-black background (#05110c to #0b1f17 subtle radial gradient), with a thin bright mint-green " +
	"(#1fffa9) inner border glow.\n" +
	"BRAND COLOR: mint green #1fffa9 (the exact green of the attached logo) on near-black. White only for small highlights.\n" +
	"PRODUCER MARK (critical): the attached logo (the green rounded letter 'e' cut by a diagonal bar) is the mark of the producer, " +
	"Estúdios Nave. Copy its exact shape. {marca}\n" +
	"NO TEXT: no words, letters or numbers anywhere (the logo mark shape is the only exception). Do NOT use the OBS logo " +
	"or any other company's logo.\n" +
	"STYLE: modern flat vector icon with a subtle soft glow, crisp edges, like a premium Windows 11 / macOS app icon. " +
	"Razor sharp, no noise, no JPEG artifacts.\n";

const VARIANTES = {
	a:
		"MAIN SYMBOL: a bold, simple podcast microphone (rounded capsule head with a grille pattern, short stand) in mint green, " +
		"centered, with two or three broadcast signal arcs on each side (live streaming). The producer mark goes small " +
		"(about 22% of the tile width) in the lower-right corner of the tile, in mint green.",
	b:
		"MAIN SYMBOL: the producer mark itself, large and centered (about 55% of the tile width), in mint green, turned into " +
		"a broadcast icon: two or three thin concentric signal arcs radiate from its right side like a live transmission, " +
		"and a small solid red-coral (#ff4d5e) 'live' dot sits at the top-right of the tile.",
	c:
		"MAIN SYMBOL: a front view of a classic podcast microphone whose round head is formed by the producer mark (the green " +
		"'e' with its diagonal bar becomes the microphone head), on a short mint-green stand, with two thin signal arcs on " +
		"each side. Centered, about 60% of the tile height.",
};

function codex() {
	const pasta = path.join(process.env.LOCALAPPDATA, "OpenAI", "Codex", "bin");
	const c = fs
		.readdirSync(pasta)
		.map((d) => path.join(pasta, d, "codex.exe"))
		.filter((x) => fs.existsSync(x))
		.sort((x, y) => fs.statSync(y).mtimeMs - fs.statSync(x).mtimeMs);
	if (!c.length) throw new Error("codex.exe não encontrado");
	return c[0];
}

function gerar(v) {
	return new Promise((resolve) => {
		fs.mkdirSync(SAIDA, { recursive: true });
		const destino = path.join(SAIDA, "icone-" + v + ".png");
		const texto = BASE.replace("{marca}", VARIANTES[v].includes("producer mark itself") ? "" : "") + VARIANTES[v] + "\n";
		const instr =
			"You are generating ONE image. Use your built-in image generation tool (image_gen) EXACTLY ONCE, passing ALL attached " +
			"reference images to it, with the prompt below. Do not draw the image with code, do not composite or paste images, do " +
			"not edit any existing file, do not generate more than one image.\nAfter the image is generated, copy the generated PNG " +
			"file (from your generated_images folder) to this exact path:\n" +
			destino +
			"\nThen reply with only the final path and the pixel size of the copied file.\n\n=== IMAGE PROMPT ===\n";
		const args = ["exec", "--skip-git-repo-check", "-s", "workspace-write", "-c", 'model_reasoning_effort="medium"'];
		for (const r of REFS) args.push("-i", r);
		args.push("-");
		const p = spawn(codex(), args, { cwd: SAIDA });
		let log = "";
		p.stdout.on("data", (d) => (log += d));
		p.stderr.on("data", (d) => (log += d));
		p.on("close", () => {
			fs.writeFileSync(path.join(SAIDA, "icone-" + v + ".log.txt"), log);
			resolve(v + (fs.existsSync(destino) ? " OK" : " FALHOU"));
		});
		p.stdin.end(instr + texto, "utf8");
	});
}

const nomes = process.argv.slice(2).length ? process.argv.slice(2) : Object.keys(VARIANTES).filter((v) => !fs.existsSync(path.join(SAIDA, "icone-" + v + ".png")));
Promise.all(nomes.map(gerar)).then((r) => console.log(r.join("\n")));
