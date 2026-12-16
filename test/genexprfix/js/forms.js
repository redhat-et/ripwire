const aFnExpr = async function () {};
const asyncArrow = async () => {};
function* genDecl() {}
async function* asyncGenDecl() {}
const f = function* () { helperA(); }, g = async function* () { helperB(); };
function helperA() {}
function helperB() {}
