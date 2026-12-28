import { JsBase, bases } from "./base.js";
import * as ns from "./base.js";

const mixin = (b) => b;

export class JsA extends JsBase {}

export class JsB extends ns.JsBase {}

export class JsE extends mixin(JsBase) {}

export const JsK = class extends JsBase {};

export const JsNamed = class JsNamedExpr extends JsBase {};

export class JsParen extends (JsBase) {}

export class JsSub extends bases[0] {}
