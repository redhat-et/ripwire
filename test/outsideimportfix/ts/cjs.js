const path = require("node:path");

function viaRequire() {
  return path.resolve("x");
}
module.exports = { viaRequire };
