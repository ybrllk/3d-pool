// The break, worked out once: `along` is the way the white goes, `across` to its side, both from the first ball of the rack.
const ROWS = [[1], [11, 5], [2, 8, 10], [9, 7, 14, 4], [6, 12, 3, 13, 15]];
const STEP = 1 / 480, STOP = 0.42, BACK = 1.1; // The white stops itself, then draws back to its place
export const SECONDS = 3;

export function rack(r) {
    return ROWS.flatMap((row, i) => row.map((n, j) => ({ n, along: i * r * 1.735, across: (j - i / 2) * r * 2.005 })));
}

/** 60 pictures a second; in each [along, across] of the white, then of the rack's balls in their order. */
export function breakShot({ r, white }) {
    const fast = r / 53;
    const balls = [{ x: white.along, y: 0, vx: 2600 * fast, vy: 26 * fast, r: white.r, m: 4 }, ...rack(r).map((b) => ({ x: b.along, y: b.across, vx: 0, vy: 0, r, m: 1 }))];
    const frames = [], drag = Math.exp(-0.35 * STEP);
    let stopped = null;
    for (let k = 0; k <= SECONDS * 480; ++k) {
        const t = k * STEP;
        if (!stopped && t > STOP) stopped = [balls[0].x, balls[0].y];
        if (k % 8 === 0) {
            const u = stopped ? Math.min(1, (t - STOP) / BACK) : 0, e = u * u * (3 - 2 * u);
            const place = stopped ? [stopped[0] + (white.along - stopped[0]) * e, stopped[1] * (1 - e)] : [balls[0].x, balls[0].y];
            frames.push([place, ...balls.slice(1).map((b) => [b.x, b.y])]);
        }
        const moving = stopped ? balls.slice(1) : balls;
        for (const b of moving) { b.x += b.vx * STEP; b.y += b.vy * STEP; b.vx *= drag; b.vy *= drag; }
        for (let i = 0; i < moving.length; ++i)
            for (let j = i + 1; j < moving.length; ++j) {
                const p = moving[i], q = moving[j], dx = q.x - p.x, dy = q.y - p.y, d = Math.hypot(dx, dy);
                if (d >= p.r + q.r) continue;
                const nx = dx / d, ny = dy / d, v = (p.vx - q.vx) * nx + (p.vy - q.vy) * ny;
                if (v <= 0) continue;
                const push = (1.95 * v) / (1 / p.m + 1 / q.m);
                p.vx -= (push / p.m) * nx; p.vy -= (push / p.m) * ny;
                q.vx += (push / q.m) * nx; q.vy += (push / q.m) * ny;
            }
    }
    return frames;
}
