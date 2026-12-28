import assert from "node:assert/strict";
import { test } from "node:test";
import { SECONDS, breakShot, rack } from "../public/js/break.js";

const wide = { r: 53, white: { along: -574, r: 135 } }, tall = { r: 29, white: { along: -167, r: 84 } };

test("fifteen balls, each once, none on top of another", () => {
    const balls = rack(53);
    assert.deepEqual(balls.map((b) => b.n).sort((a, b) => a - b), Array.from({ length: 15 }, (_, i) => i + 1));
    for (const a of balls) for (const b of balls) if (a !== b) assert.ok(Math.hypot(a.along - b.along, a.across - b.across) >= 2 * 53);
});

for (const [name, table] of Object.entries({ wide, tall }))
    test(`${name}: the break starts from the rack, scatters it, and the white comes home`, () => {
        const frames = breakShot(table), balls = rack(table.r);
        assert.ok(frames.length > SECONDS * 60);
        assert.deepEqual(frames[0], [[table.white.along, 0], ...balls.map((b) => [b.along, b.across])]);
        const end = frames.at(-1);
        assert.ok(Math.hypot(end[0][0] - table.white.along, end[0][1]) < 1e-6);
        balls.forEach((b, i) => assert.ok(Math.hypot(end[i + 1][0] - b.along, end[i + 1][1] - b.across) > table.r, `ball ${b.n} moved`));
        assert.deepEqual(breakShot(table), frames);
    });
