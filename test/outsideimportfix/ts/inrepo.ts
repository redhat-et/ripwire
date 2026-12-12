import helpers from "./util/helpers";
import runAll from "./util/runner";

export function useHelpers() {
  return helpers.normalize("x");
}

export function useRunner() {
  return runAll();
}
