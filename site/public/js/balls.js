// The balls, coloured as in the game: 1 to 8 whole, 9 and up with a stripe, and round again (src/app/ui/theme.cpp).
const COLOURS = ["#f2b71c", "#1f4fd1", "#c21f26", "#5a2a9c", "#ee7a14", "#107a45", "#7a1420", "#17161a"];
let shapes = 0;

/** SVG text of ball n, 100 by 100. `ringed`: with a dark edge, for a light ground. */
export function ball(n, ringed = false) {
    const colour = COLOURS[(n - 1) % 8], id = `ball${++shapes}`, digits = String(n).length;
    const size = [0, 34, 28, 21, 16, 13, 11][digits], half = [0, 25, 25, 26, 27, 28, 29][digits];
    return `<svg class="ball" viewBox="0 0 100 100" aria-hidden="true">` +
        (n > 8
            ? `<defs><clipPath id="${id}"><circle cx="50" cy="50" r="50"/></clipPath></defs><g clip-path="url(#${id})"><rect width="100" height="100" fill="#f7f4ea"/><rect y="22" width="100" height="56" fill="${colour}"/></g>`
            : `<circle cx="50" cy="50" r="50" fill="${colour}"/>`) +
        `<circle cx="50" cy="50" r="${half}" fill="#f7f4ea"/><text x="50" y="${50 + size * 0.355}" font-size="${size}" text-anchor="middle" fill="#17161a">${n}</text>` +
        (ringed ? `<circle cx="50" cy="50" r="47" fill="none" stroke="#17161a" stroke-width="6"/>` : "") + `</svg>`;
}
