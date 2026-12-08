import fs from "node:fs/promises";

export async function load() {
  return fs.readFile("x");
}
