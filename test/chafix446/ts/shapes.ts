import { TsBase, TsI, TsJ } from "./base";
import * as ns from "./base";

function Mixin<T>(b: T): T {
    return b;
}

export class TsA extends TsBase {}

export class TsB extends ns.TsBase {}

export class TsC<T> extends TsBase<T> implements TsI, TsJ<T> {}

export class TsD implements ns.TsI {}

export class TsE extends Mixin(TsBase) {}

export const TsK = class extends TsBase {};

export class TsG implements TsI, /* a comment between two types */ TsJ<number> {}

export interface TsIface extends TsI, TsJ<string> {}

export abstract class TsAbs extends TsBase implements TsI {}
