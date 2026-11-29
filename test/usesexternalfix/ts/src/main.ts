import * as _ from 'lodash';
import * as strings from './strings';

export function external(s: string): string { return _.camelCase(s); } // the dependency's camelCase: no use of ./strings camelCase

export function internal(s: string): string { return strings.camelCase(s); } // the in-tree module: a use
