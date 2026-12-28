// A screenshot made small enough to send: drawn again, which also drops whatever the file says about where and when.
const SIDE = 1600, AIM = 220 * 1024, MOST = 400 * 1024;

const toBlob = (canvas, type, quality) => new Promise((done) => canvas.toBlob(done, type, quality));

/** {blob, w, h}, or throws "picture" (not one this browser can read) or "big". */
export async function shrink(file) {
    let image;
    try {
        image = await createImageBitmap(file);
    } catch {
        throw "picture";
    }
    let best = null;
    for (let side = SIDE; side >= 400; side *= 0.7) {
        const scale = Math.min(1, side / Math.max(image.width, image.height));
        const canvas = Object.assign(document.createElement("canvas"), { width: Math.max(1, Math.round(image.width * scale)), height: Math.max(1, Math.round(image.height * scale)) });
        const pen = canvas.getContext("2d");
        pen.fillStyle = "#fff"; // JPEG knows no see-through
        pen.fillRect(0, 0, canvas.width, canvas.height);
        pen.drawImage(image, 0, 0, canvas.width, canvas.height);
        for (const quality of [0.85, 0.7, 0.55]) {
            let blob = await toBlob(canvas, "image/webp", quality);
            if (blob?.type !== "image/webp") blob = await toBlob(canvas, "image/jpeg", quality);
            if (blob && (!best || blob.size < best.blob.size)) best = { blob, w: canvas.width, h: canvas.height };
            if (best?.blob.size <= AIM) return best;
        }
    }
    if (best?.blob.size <= MOST) return best;
    throw "big";
}

export const base64 = (blob) => new Promise((done, failed) => {
    const reader = new FileReader();
    reader.onload = () => done(reader.result.slice(reader.result.indexOf(",") + 1));
    reader.onerror = failed;
    reader.readAsDataURL(blob);
});
