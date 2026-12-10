import mylib, { vendorJoin } from "mylib";

export function viaLink() {
  return mylib.vendorJoin("a", "b");
}

export function viaLinkNamed() {
  return vendorJoin("c", "d");
}
