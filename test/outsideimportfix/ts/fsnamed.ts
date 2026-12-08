import { promises } from "node:fs";

export async function loadNamed() {
  return promises.readFile("x");
}
