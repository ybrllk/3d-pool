// The testers as a file that a spreadsheet opens.
const day = (at) => new Date(at).toISOString().slice(0, 10);

/** Quoted, and never a formula: a name is whatever a stranger typed. */
const cell = (x) => `"${String(x).replace(/^(?=[=+\-@\t\r])/, "'").replaceAll('"', '""')}"`;

export const asFile = (testers) => "\ufeff" + [["email", "name", "comments", "first", "last"], ...testers.map((t) => [t.email, t.name, t.comments, day(t.first), day(t.last)])]
    .map((row) => row.map(cell).join(",") + "\r\n").join("");
