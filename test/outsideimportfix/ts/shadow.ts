import path from "node:path";
import { PathBuilder } from "./util/builder";

export function build() {
  const path = new PathBuilder();
  return path.resolve("y");
}

export function outer() {
  return path.resolve("z");
}
