#!/usr/bin/env python3
# pipeline.py — one driver for ripwire's learned tree tables: the first-pass LTR rerank (bench/ltr), learned stage 2 (bench/stage2) and,
# where this checkout has it, the learned --given (bench/given). Each stage takes explicit inputs, runs the committed script that does the
# work, and prints the hash it produced next to the hash the table's DATA_LOCK.json (or sets/SETS.json) expects. TRAINING.md is the method.
#
#   pipeline.py verify                                   every committed model -> its generated header (byte for byte), model/lock hashes,
#                                                        question-set reference hashes, the frozen harness copy. No data needed. Exit 1 on
#                                                        any mismatch. test/learnedreprocheck.sh runs it.
#   pipeline.py header --table T [--model F] [--out H]   regenerate one header; compares with the committed src/ header unless --out
#   pipeline.py ids    --set tune|dev|fresh253|fresh2 --out DIR      id files from the committed references (the eval harness reads them)
#   pipeline.py mine   --set S --rows FILE               check a (re-)mined rows file (.json list, or .jsonl for pairs) against sets/S row by row
#   pipeline.py mine   --set S --plan | --run            the miner commands that build S (network: GitHub through the user's own `gh` login)
#   pipeline.py dump   --table stage2|ltr --binary B --ids IDS --frozen DIR --rows-name NAME --out PREFIX --featdir DIR [--query-chars N]
#                      [--jobs N] [--npz OUT --rows ROWS]          the binary writes its own features (RIPWIRE_*_FEATURES) over a set
#   pipeline.py dump   --table given --binary B --ids IDS --featdir DIR [--jobs N]
#   pipeline.py mine   --set ml:<lang> --plan | --run     the multi-language miner (multilang/ml_*.py) for one language: repos, candidates, diffs
#   pipeline.py dump   --table ml --langs L1,L2 --binary B --given-binary G [--jobs 2]
#                      checkout at base, gold from ripwire's own spans, the binary's stage-2 / LTR / --given dumps (multilang/ml_dump.py)
#   pipeline.py mine   --set ml:<lang> --lock [--binary B --given-binary G]   rows, splits and DATA_LOCK.json; compares with multilang/locks/<lang>.json
#   pipeline.py train  --table stage2 --featdir D --ext EXT.json --rows ROWS --out DIR
#   pipeline.py train  --table ltr --data A.npz --extra-data B.npz --rows ROWS560 --extra-rows ROWS --out DIR
#   pipeline.py train  --table given --featdir D --rows ROWS --out DIR
#   pipeline.py train  --table pooled --out DIR [--work W] (the opt-in pooled table: bench/stage2/pooled/DATA_LOCK.json's inputs and opts;
#                                                          --work: rebuild the instance caches and spans from the raw dumps into W first)
#   pipeline.py pooled [--model FILE]                     (the pooled table vs its lock, and gen_header.py's loader checks on it)
#   pipeline.py cv     --table stage2 --off PREFIX --featdir D --models DIR/models.json --rows ROWS --ids IDS --out OUT.json
#   pipeline.py cv     --table ltr --data A.npz --out PREFIX [--seed S --train-data B.npz --train-rows ROWS]
# Learner settings default to the locked ones (DATA_LOCK.json train_cmd); a flag passed after `--` goes to the underlying script unchanged.
import argparse, csv, glob, hashlib, json, os, shlex, subprocess, sys, tempfile

HERE = os.path.dirname( os.path.abspath( __file__ ) )
REPO = os.path.abspath( os.path.join( HERE, "..", ".." ) )
PY = sys.executable
SETS = os.path.join( HERE, "sets" )
# A held-out question set's ids are never committed (house rule: no Multi-SWE-bench, fresh2, fresh3 or GA3 ids or text in the repo). Their
# reference files live in RIPWIRE_SETS_DIR; SETS.json still pins each file's sha256, which is a hash, not an id. HELD_OUT names them.
SETS_DIR = os.environ.get( "RIPWIRE_SETS_DIR" ) or os.path.join( os.path.abspath( os.environ.get( "RIPWIRE_LEARNED_DATA", "learned-data" ) ), "sets" )
HELD_OUT = ( "fresh253", "fresh2" )


def set_path( name ):
    """a sets/ file's path: a held-out set's in RIPWIRE_SETS_DIR, every other in the committed bench/learned/sets/"""
    return os.path.join( SETS_DIR if os.path.splitext( name )[0] in HELD_OUT else SETS, name )
# The ltr table's training note is part of model.json (train_final.py --note) and so of its hash; DATA_LOCK.json's train_cmd omits it.
LTR_NOTE = ( "Loc-Bench V1 560 (all) + ripwire tune set 2070 (fresh/tune/rows_ripwire_tune_v073_2070.json; instance-disjoint from the frozen "
             "fresh 253), R=50" )
# `model` is the table the dir's own DATA_LOCK.json locks (train / cv write it). `compiled`, where present, is the table src/*_gen.h is
# generated from instead, with the lock that holds it (path, then the key path to its sha256): since 2026-12-18 the pooled first pass and
# the 31-column stage-2 refit (title_cover) are the compiled defaults, and model.json / model.txt / the 30-column refit stay committed and
# locked as opt-ins (RIPWIRE_LTR_MODEL, RIPWIRE_STAGE2_MODEL).
TABLES = {
    "ltr": dict( dir="bench/ltr", model="model.json", header="src/ltrmodel_gen.h",
                 compiled=( "bench/ltr/pooled/model_pooled.json", "bench/ltr/pooled/LTR_FROZEN.json", ( "candidate", "sha256" ) ) ),
    "stage2": dict( dir="bench/stage2", model="model.txt", header="src/stage2model_gen.h",
                    compiled=( "bench/stage2/model_pooled_title.txt", "bench/ltr/pooled/TITLE_LOCK.json", ( "table_sha256", ) ) ),
    "given": dict( dir="bench/given", model="model.txt", header="src/givenmodel_gen.h" ),
}
FAILS = []
SKIPS = []   # held-out set files verify could not reach (disclosed, never counted as OK)
POOLED = dict( dir="bench/stage2/pooled", model="bench/stage2/model_pooled.txt", lock="bench/stage2/pooled/DATA_LOCK.json" )
# the stage-2 table refit on the combined re-dump (the pooled first pass's order): bench/ltr/pooled/redump.py's output, redump_lock.py's lock
REFIT = dict( dir="bench/ltr/pooled", model="bench/stage2/model_pooled_refit.txt", lock="bench/ltr/pooled/REDUMP_LOCK.json" )
# the same refit with a 31st column, title_cover, read from ifm_title.py's side files (TITLE_LOCK.json adds their sha256): the compiled default
TITLE = dict( dir="bench/ltr/pooled", model="bench/stage2/model_pooled_title.txt", lock="bench/ltr/pooled/TITLE_LOCK.json" )
LOCKED = { "pooled": dict( POOLED, label="pooled/DATA_LOCK.json" ), "refit": dict( REFIT, label="ltr/pooled/REDUMP_LOCK.json" ),
           "title": dict( TITLE, label="ltr/pooled/TITLE_LOCK.json" ) }


def sha_file( p ):
    with open( p, "rb" ) as fh:
        return hashlib.file_digest( fh, "sha256" ).hexdigest()


def dir_digest( d, pattern="*" ):
    """the locks' dump_files_digest rule: sha256 over the files in sorted name order of: name, a NUL byte, the raw 32-byte sha256 of the file"""
    h, n = hashlib.sha256(), 0
    for f in sorted( glob.glob( os.path.join( d, pattern ) ), key=os.path.basename ):
        if os.path.isfile( f ):
            h.update( os.path.basename( f ).encode() + b"\0" + bytes.fromhex( sha_file( f ) ) ); n += 1
    return n, h.hexdigest()


def report( what, got, want ):
    """one line: produced vs expected; a mismatch is recorded (verify exits 1) — an expectation of None is printed, not judged"""
    if want is None:
        print( f"  {what}: produced {got}  (no locked value)" ); return True
    ok = got == want
    print( f"  {what}: produced {got}  expected {want}  {'OK' if ok else 'MISMATCH'}" )
    if not ok:
        FAILS.append( what )
    return ok


def lock_of( table ):
    p = os.path.join( REPO, TABLES[table]["dir"], "DATA_LOCK.json" )
    return json.load( open( p ) ) if os.path.exists( p ) else None


def model_sha_expected( table, lock ):
    return lock.get( "model_json_sha256" ) if table == "ltr" else lock.get( "models_sha256", {} ).get( "all.txt" )


def run( cmd, env=None, cwd=None ):
    print( "  $ " + " ".join( shlex.quote( c ) for c in cmd ), flush=True )
    r = subprocess.run( cmd, env=dict( os.environ, **( env or {} ) ), cwd=cwd )
    if r.returncode != 0:
        sys.exit( f"pipeline.py: command failed with exit {r.returncode}" )


def gen_header( table, model, out ):
    gen = os.path.join( REPO, TABLES[table]["dir"], "gen_header.py" )
    r = subprocess.run( [ PY, gen, model, out ], capture_output=True, text=True )
    if r.returncode != 0:
        sys.exit( f"pipeline.py: {gen} failed: {r.stderr.strip()}" )


# ── header / verify ──────────────────────────────────────────────────────────────────────────────────────────────────────────────
def compiled_model( table ):
    """the table src/*_gen.h is generated from: `compiled` when the table has one, else the dir's locked model"""
    t = TABLES[table]
    return os.path.join( REPO, t["compiled"][0] ) if "compiled" in t else os.path.join( REPO, t["dir"], t["model"] )


def compiled_lock_sha( table ):
    path, keys = TABLES[table]["compiled"][1:]
    v = json.load( open( os.path.join( REPO, path ) ) )
    for k in keys:
        v = v[k]
    return v


def header( table, model=None, out=None, quiet=False ):
    t = TABLES[table]
    model = model or compiled_model( table )
    committed = os.path.join( REPO, t["header"] )
    if out:
        gen_header( table, model, out ); report( f"{table} header {os.path.relpath( out )}", sha_file( out ), None ); return
    with tempfile.TemporaryDirectory() as td:
        tmp = os.path.join( td, os.path.basename( committed ) )
        gen_header( table, model, tmp )
        if not os.path.exists( committed ):
            report( f"{table} header (no committed {t['header']} on this branch)", sha_file( tmp ), None ); return
        report( f"{table} header {t['header']} regenerated from {os.path.relpath( model, REPO )}", sha_file( tmp ), sha_file( committed ) )


def locked_table( which, model=None ):
    """a locked stage-2 table (LOCKED: the pooled table, the re-dump's refit, the refit with title_cover): its sha256 is its lock's, and
    gen_header.py's loader checks accept it (F = 30 or 31)"""
    t = LOCKED[which]
    model = model or os.path.join( REPO, t["model"] )
    lock = json.load( open( os.path.join( REPO, t["lock"] ) ) )
    report( f"stage2 {os.path.basename( model )} sha256 vs {t['label']}", sha_file( model ), lock["table_sha256"] )
    with tempfile.TemporaryDirectory() as td:
        r = subprocess.run( [ PY, os.path.join( REPO, "bench", "stage2", "gen_header.py" ), model, os.path.join( td, "h.h" ) ], capture_output=True, text=True )
    report( f"stage2 {os.path.basename( model )} passes gen_header.py's loader checks", r.returncode == 0, True )


def verify_table( table ):
    """one table: the dir's locked model, the compiled table against its own lock (when it has one), and the header regenerated from it"""
    t = TABLES[table]
    model = os.path.join( REPO, t["dir"], t["model"] )
    lock = lock_of( table )
    if not os.path.exists( model ) or lock is None:
        print( f"  {table}: not on this branch ({t['dir']}/{t['model']} or DATA_LOCK.json absent), skipped" ); return
    report( f"{table} {t['dir']}/{t['model']} sha256 vs DATA_LOCK.json", sha_file( model ), model_sha_expected( table, lock ) )
    if "compiled" in t:
        report( f"{table} compiled table {t['compiled'][0]} sha256 vs {t['compiled'][1]}", sha_file( compiled_model( table ) ),
                compiled_lock_sha( table ) )
    header( table )


def verify( _a ):
    print( "# models and generated headers" )
    for table in TABLES:
        verify_table( table )
    if os.path.exists( os.path.join( REPO, POOLED["lock"] ) ):
        print( "# the opt-in pooled stage-2 table" )
        locked_table( "pooled" )
    if os.path.exists( os.path.join( REPO, REFIT["lock"] ) ):
        print( "# the stage-2 table refit on the combined re-dump" )
        locked_table( "refit" )
    if os.path.exists( os.path.join( REPO, TITLE["lock"] ) ):
        print( "# the same refit with title_cover (column 31), the compiled default" )
        locked_table( "title" )
    print( "# question-set references (sets/SETS.json)" )
    S = json.load( open( os.path.join( SETS, "SETS.json" ) ) )
    verify_set_files( S )
    report( "sets/exclude_repos_public.txt", sha_file( os.path.join( SETS, "exclude_repos_public.txt" ) ), S["exclude_repos"]["public_sha256"] )
    f3 = S.get( "fresh3", {} )
    sealed_ok = all( len( f3.get( k, "" ) ) == 64 for k in ( "ids_sorted_sha256", "repos_sorted_lower_sha256", "rows_sha256" ) ) and "file" not in f3
    report( "fresh3 is a commitment only (three sha256 values, no list file)", sealed_ok, True )
    print( "# multi-language mining (multilang/): the exclusion list and split rule every committed per-language lock was made with" )
    ex = json.load( open( os.path.join( HERE, "multilang", "EXCLUDE.json" ) ) )
    report( "multilang/EXCLUDE.json keeps the Python union (sets/SETS.json union_sorted_sha256)", ex["python_union_sorted_sha256"],
            S["exclude_repos"]["union_sorted_sha256"] )
    sys.path.insert( 0, os.path.join( HERE, "multilang" ) )
    import ml_common as MLC
    for f in sorted( glob.glob( os.path.join( HERE, "multilang", "locks", "*.json" ) ) ):
        k = json.load( open( f ) )
        report( f"multilang/locks/{os.path.basename( f )} exclusion list", k["exclude_sha256"], ex["sha256"] )
        report( f"multilang/locks/{os.path.basename( f )} split salt", k["splits"]["salt"], MLC.SPLIT_SALT )
    # 2026-12-18 re-pinned: the query is title + newline + body for a binary whose --help states the title rule (run_locbench.title_rule),
    # which folds that newline to a space, so every ranker sees the bytes it saw before; any older binary still gets the one-line query.
    print( "# the frozen harness the eval worker imports" )
    report( "bench/locbench/run_locbench.py", sha_file( os.path.join( REPO, "bench", "locbench", "run_locbench.py" ) ),
            "f6009e452beb6befe72deffd1a512bb1ab1cb9ef08f03a5b9a643f530e9d0551" )
    if SKIPS:
        print( f"# verify: SKIPPED (held-out files unavailable; set RIPWIRE_SETS_DIR): {', '.join( SKIPS )}" )
    print( f"# verify: {'FAIL: ' + ', '.join( FAILS ) if FAILS else 'all hashes match'}" )
    sys.exit( 1 if FAILS else 0 )


# ── ids / mine ───────────────────────────────────────────────────────────────────────────────────────────────────────────────────
def verify_set_files( S ):
    """each pinned sets/ file against SETS.json; a held-out one absent from RIPWIRE_SETS_DIR is disclosed as SKIPPED, never reported OK"""
    for name, v in sorted( S.items() ):
        if "file" not in v or "tsv_sha256" not in v:
            continue
        p = set_path( v["file"] )
        if name in HELD_OUT and not os.path.exists( p ):
            print( f"  sets/{v['file']}: held-out, not in the repo; unavailable at {SETS_DIR} (RIPWIRE_SETS_DIR), its sha256 check SKIPPED" )
            SKIPS.append( v["file"] )
        else:
            report( f"sets/{v['file']}", sha_file( p ), v["tsv_sha256"] )


def read_tsv( name ):
    """a sets/ TSV as one dict per row, keyed by its header (the stdlib reader, no quoting: every field is raw text)"""
    p = set_path( name )
    if not os.path.exists( p ):
        sys.exit( f"pipeline.py: {name} is a held-out set kept outside the repo; it is not at {p} (set RIPWIRE_SETS_DIR)" )
    with open( p, newline="" ) as fh:
        return list( csv.DictReader( fh, delimiter="\t", quoting=csv.QUOTE_NONE ) )


def ids( a ):
    os.makedirs( a.out, exist_ok=True )
    rows = read_tsv( f"{a.set}.tsv" )
    lists = { f"{a.set}_ids.txt": [ r["instance_id"] for r in rows ] }
    if a.set == "dev":
        for h in "AB":
            lists[f"dev{h}_ids.txt"] = [ r["instance_id"] for r in rows if r["half"] == h ]
            lists[f"dev{h}_eval_ids_now.txt"] = [ r["instance_id"] for r in rows if r["half"] == h and r["evaluable"] == "1" ]
        lists["dev_eval_ids_now.txt"] = [ r["instance_id"] for r in rows if r["evaluable"] == "1" ]
    for fn, lst in lists.items():
        p = os.path.join( a.out, fn ); open( p, "w" ).write( "".join( f"{i}\n" for i in lst ) )
        report( f"{fn} ({len( lst )} ids)", sha_file( p ), None )


def row_digest( r ):
    return hashlib.sha256( json.dumps( r, sort_keys=True, ensure_ascii=False, separators=( ",", ":" ) ).encode() ).hexdigest()[:16]


MINE_PLAN = {   # the commands that built each set, in order; {D} = the data root's directory for that set, {L} = bench/learned
    "tune": [ "python3 -I {L}/mine/mine.py candidates {D}/candidates.json",
              "python3 -I {L}/mine/build_tune.py {D}/built_K20.json",
              "python3 -I {L}/mine/freeze_tune.py" ],
    "pairs_first": [ "python3 -I {L}/pairs/fetch_pairs.py select {D}/sel.json",
                     "python3 -I {L}/pairs/fetch_pairs.py fetch {D}/sel.json {D}/pairs.jsonl --jobs=2" ],
    "dev": [ "python3 -I {L}/dev/build_rows.py", "python3 -I {L}/dev/fetch_bases.py",
             "python3 -I {L}/dev/build_rows.py" ],   # again: the evaluable-id lists must see the base commits the fetch just added
    "pairs_ext": [ "bash {L}/pairs/ext/run_ext.sh", "python3 -I {L}/pairs/f1_filter.py" ],
}


ML = os.path.join( HERE, "multilang" )
ML_LANGS = ( "java", "ts", "js", "go", "rust", "c", "cpp", "csharp", "ruby" )


def ml_mine( a, lang ):
    """the multi-language miner's stages 1-3 for one language (--plan prints, --run runs), or its lock (--lock)"""
    if lang not in ML_LANGS:
        sys.exit( f"pipeline.py: no multi-language set {lang!r}; known: {', '.join( ML_LANGS )}" )
    if a.lock:
        run( [ PY, os.path.join( ML, "ml_lock.py" ), lang ] + ( [ f"--bin={a.binary}" ] if a.binary else [] )
             + ( [ f"--given-bin={a.given_binary}" ] if a.given_binary else [] ) )
        sys.path.insert( 0, ML )
        import ml_common as M
        got = json.load( open( os.path.join( M.ROOT, lang, "DATA_LOCK.json" ) ) )
        committed = os.path.join( ML, "locks", f"{lang}.json" )
        want = json.load( open( committed ) ) if os.path.exists( committed ) else {}
        for k in ( "rows_file_sha256", "pairs_jsonl_sha256" ):
            report( f"ml:{lang} {k}", got["hashes"][k], want.get( "hashes", {} ).get( k ) )
        for k in ( "dump_json", "s2_q1200", "s2_qfull", "ltr_q1200", "ltr_qfull", "given" ):
            report( f"ml:{lang} {k} digest", got["hashes"][k]["digest"], want.get( "hashes", {} ).get( k, {} ).get( "digest" ) )
        report( f"ml:{lang} exclusion list sha256", got["exclude_sha256"], want.get( "exclude_sha256" ) )
        return
    plan = [ f"python3 {ML}/ml_exclude.py --rows=<eval rows files> --public={SETS}/exclude_repos_public.txt --multiswe=<Multi-SWE-bench trees> "
             f"--names-dir=<sealed set repos dir> --python-pairs=<pairs_ext.jsonl,pairs.jsonl>   (once, before any language)",
             f"python3 {ML}/ml_repos.py {lang}",
             f"python3 {ML}/ml_cands.py {lang} --keep-repos=60 --min-cands=6 --max-pages=4",
             f"python3 {ML}/ml_fetch.py {lang} --per-repo=12 --min-cands=6 --jobs=2" ]
    for c in plan:
        if a.plan or c.endswith( "(once, before any language)" ):
            print( c ); continue
        run( shlex.split( c ) )


def mine( a ):
    if a.set.startswith( "ml:" ):
        return ml_mine( a, a.set[3:] )
    S = json.load( open( os.path.join( SETS, "SETS.json" ) ) )
    if a.set not in S or "file" not in S[a.set]:
        sys.exit( f"pipeline.py: no committed references for {a.set!r} (fresh3 is sealed: only its commitment is committed)" )
    if a.plan or a.run:
        import learned_paths as LP
        sub = { "tune": LP.TUNE, "dev": LP.DEV, "pairs_first": LP.PAIRS, "pairs_ext": LP.PAIRS }.get( a.set )
        if sub is None:
            sys.exit( f"pipeline.py: {a.set} is a held-out set; its miner run is described in TRAINING.md, not replayed here" )
        for c in MINE_PLAN[a.set]:
            cmd = c.format( D=sub, L=HERE )
            print( cmd ) if a.plan else run( shlex.split( cmd ) )
        if a.plan:
            return
    if not a.rows:
        sys.exit( "pipeline.py mine: give --rows FILE to check, or --plan / --run" )
    v = S[a.set]
    pairs = a.set.startswith( "pairs" )
    if pairs:
        rows = [ json.loads( l ) for l in open( a.rows ) if l.strip() ]
        rows = [ r for r in rows if r.get( "status" ) == "ok" ]
        key = lambda r: ( r["repo"], str( r["pr"] ) )
    else:
        rows = json.load( open( a.rows ) )
        key = lambda r: r["instance_id"]
    want = { ( ( r["repo"], r["pr"] ) if pairs else r["instance_id"] ): r["row16"] for r in read_tsv( v["file"] ) }
    got = { key( r ): row_digest( r ) for r in rows }
    same = sum( 1 for k in want if got.get( k ) == want[k] )
    changed = sum( 1 for k in want if k in got and got[k] != want[k] )
    print( f"  {a.set}: {len( want )} committed rows; {same} identical, {changed} changed, {len( set( want ) - set( got ) )} missing, "
           f"{len( set( got ) - set( want ) )} not in the committed set" )
    report( f"{a.set} rows file sha256", sha_file( a.rows ), v.get( "rows_sha256" ) or v.get( "source_sha256" ) )


# ── dump / train / cv ────────────────────────────────────────────────────────────────────────────────────────────────────────────
def ml_dump( a, extra ):
    """the multi-language dump: a.jobs ml_dump.py workers over the languages in a.langs (each deals the repos round-robin)"""
    if not ( a.langs and a.binary and a.given_binary ):
        sys.exit( "pipeline.py dump --table ml: give --langs, --binary and --given-binary" )
    procs = [ subprocess.Popen( [ PY, os.path.join( HERE, "multilang", "ml_dump.py" ), str( w ), str( a.jobs ), f"--langs={a.langs}",
                                  f"--bin={a.binary}", f"--given-bin={a.given_binary}" ] + extra ) for w in range( a.jobs ) ]
    rcs = [ p.wait() for p in procs ]
    print( f"  ml dump workers exit {rcs} (logs: <LEARNED_MULTILANG>/logs/dump_w*.log)" )
    if any( rcs ):
        sys.exit( 1 )


def dump( a, extra ):
    if not ( a.binary and a.ids and a.featdir ):
        sys.exit( f"pipeline.py dump --table {a.table}: give --binary, --ids and --featdir" )
    lock = lock_of( a.table ) or {}
    if a.table == "given":
        run( [ PY, os.path.join( HERE, "given", "given_dump_run.py" ), a.binary, a.ids, a.featdir, str( a.jobs ) ] + extra )
        n, d = dir_digest( a.featdir, "*.json" )
        print( f"  given dump: {n} instance files (the lock's digest covers feat/*.tsv too: see DATA_LOCK.json dump_files_digest_rule)" ); return
    env = dict( EVAL_FROZEN=os.path.abspath( a.frozen ), EVAL_ROWS_NAME=a.rows_name, EVAL_JOBS=str( a.jobs ) )
    if a.n:
        env["EVAL_N"] = str( a.n )
    if a.query_chars:
        env["EVAL_QUERY_CHARS"] = str( a.query_chars )
    os.makedirs( a.featdir, exist_ok=True )
    if a.table == "stage2":
        env.update( RIPWIRE_STAGE2="1", EVAL_S2FEAT=os.path.abspath( a.featdir ) )
    else:
        env.update( RIPWIRE_LTR="0", RIPWIRE_LTR_FEATURES=os.path.abspath( a.featdir ) + "/" )
    run( [ PY, os.path.join( HERE, "eval", "eval.py" ), a.binary, a.ids, a.out ] + extra, env=env )
    n, d = dir_digest( a.featdir )
    print( f"  {n} dump files" )
    report( f"{a.table} dump digest", d, lock.get( "dump_files_digest" ) if a.table == "stage2" else None )
    if a.table == "ltr" and a.npz:
        run( [ PY, os.path.join( REPO, "bench", "ltr", "build_dataset.py" ), a.featdir, a.out, a.ids, a.npz ] + ( [ a.rows ] if a.rows else [] )
             + [ f"--query-chars={int( a.query_chars or os.environ.get( 'EVAL_QUERY_CHARS' ) or 1200 )}" ] )   # the length the dump used (worker.py reads the same env)
        report( "ltr npz", sha_file( a.npz ), None )
        print( f"  (the locked npz files: Loc-Bench {lock.get( 'npz_sha256' )}, tune {lock.get( 'tune_npz_sha256' )})" )


def fit_from_lock( lock, tag, have, out, args ):
    """report every recomputed input digest (have: (key, value) pairs) against the lock's, refit with the lock's options plus args, and
    compare the table's sha256 (args: train_pool.py's arguments beyond the lock's options)"""
    want = dict( have[1] )
    for k, v in have[0]:
        report( f"{tag} input {k}", v, want.get( k ) )
    o = lock["opts"]
    run( [ PY, os.path.join( REPO, POOLED["dir"], "train_pool.py" ), out, f"--trees={o['trees']}", f"--depth={o['depth']}", f"--minleaf={o['minleaf']}",
           f"--lr={o['lr']}", f"--pyw={o['pyw']}", f"--langw={o['langw']}", "--langs=" + ",".join( o["langs"] ) ]
         + ( [ "--extra=" + ",".join( o["extra"] ) ] if o["extra"] else [] ) + args )
    report( f"{tag} table {os.path.basename( out )}", sha_file( out ), lock["table_sha256"] )


def fresh_work( a ):
    """--work: a fresh POOL_WORK, so every cache the fit reads is rebuilt from the raw locked files"""
    if a.work:
        os.makedirs( a.work, exist_ok=True ); os.environ["POOL_WORK"] = os.path.abspath( a.work )
    return bool( a.work )


def train_pooled( a, extra ):
    """recompute every locked input digest (pooled/lock.py), then refit with the locked opts and compare the table's sha256"""
    lock = json.load( open( os.path.join( REPO, POOLED["lock"] ) ) )
    pdir = os.path.join( REPO, POOLED["dir"] )
    if fresh_work( a ):   # pool_spans.py loads the instances too
        run( [ PY, os.path.join( pdir, "pool_spans.py" ) ] + [ l for l in lock["opts"]["langs"] if l != "python" ] + [ "python:tune", "python:dev" ] )
    sys.path.insert( 0, pdir )
    import lock as PL
    fit_from_lock( lock, "pooled", ( PL.flat_inputs( PL.inputs() ), PL.flat_inputs( lock["inputs"] ) ), os.path.join( a.out, "model_pooled.txt" ), extra )


def train_refit( a, extra, which="refit" ):
    """recompute every input digest of the lock (REDUMP_LOCK.json, or TITLE_LOCK.json for which="title": the re-dump's records, feature
    files, source rows, the run binary and tables, and for the title table ifm_title.py's two side files), then refit with the locked
    options on the locked config and compare the table's sha256. --redump-out / --redump-bin: redump.py's --out and the run's binary
    directory; --side (or IFM_WORK): the side files' directory; with --work, redump_data.py rebuilds its caches (Loc-Bench spans from the
    frozen clone pool)"""
    t = LOCKED[which]
    lock = json.load( open( os.path.join( REPO, t["lock"] ) ) )
    fresh_work( a )
    side = ( a.side or os.environ.get( "IFM_WORK" ) ) if "side" in lock["inputs"] else None
    if side:
        os.environ["IFM_WORK"] = os.path.abspath( side )   # pool_feats.py's title_cover column reads the side files from here
    sys.path.insert( 0, os.path.join( REPO, t["dir"] ) )
    import redump_lock as RL
    fit_from_lock( lock, which, ( RL.flat( RL.inputs( a.redump_out, a.redump_bin, side ) ), RL.flat( lock["inputs"] ) ),
                   os.path.join( a.out, os.path.basename( t["model"] ) ), [ f"--redump={os.path.abspath( a.redump_out )}:{lock['config']}" ] + extra )


def train( a, extra ):
    if a.table in ( "refit", "title" ):
        os.makedirs( a.out, exist_ok=True ); return train_refit( a, extra, a.table )
    if a.table == "pooled":
        os.makedirs( a.out, exist_ok=True ); return train_pooled( a, extra )
    lock = lock_of( a.table ) or {}
    os.makedirs( a.out, exist_ok=True )
    if a.table == "stage2":
        run( [ PY, os.path.join( REPO, "bench", "stage2", "train.py" ), a.featdir, a.ext, a.rows, a.out ]
             + ( extra or [ "--trees=100", "--depth=3", "--minleaf=50", "--lr=0.1" ] ) )
        for f in sorted( lock.get( "models_sha256", {} ) ):
            p = os.path.join( a.out, f )
            report( f"stage2 {f}", sha_file( p ) if os.path.exists( p ) else "(not written)", lock["models_sha256"][f] )
    elif a.table == "ltr":
        report( "ltr --data npz", sha_file( a.data ), lock.get( "npz_sha256" ) )
        report( "ltr --extra-data npz", sha_file( a.extra_data ), lock.get( "tune_npz_sha256" ) )
        out = os.path.join( a.out, "model.json" )
        run( [ PY, os.path.join( REPO, "bench", "ltr", "train_final.py" ), a.data, out ]
             + ( extra or [ "--R", "50", "--trees", "300", "--depth", "3", "--lr", "0.03", "--init", "rank_log:-2", "--min-chars", "200", "--note", LTR_NOTE ] )
             + [ "--extra-data", a.extra_data, "--extra-rows", a.extra_rows ], env=dict( COMPARE_ROWS=os.path.abspath( a.rows ) ) )
        report( "ltr model.json", sha_file( out ), lock.get( "model_json_sha256" ) )
    else:
        run( [ PY, os.path.join( REPO, "bench", "given", "train.py" ), a.featdir, a.out ]
             + ( extra or [ "--trees=100", "--depth=3", "--minleaf=50", "--lr=0.1", "--trunc=20", "--prune=80", "--train=PL" ] ),
             env=dict( COMPARE_ROWS=os.path.abspath( a.rows ) ) )
        for f in sorted( lock.get( "models_sha256", {} ) ):
            p = os.path.join( a.out, f )
            report( f"given {f}", sha_file( p ) if os.path.exists( p ) else "(not written)", lock["models_sha256"][f] )


def cv( a, extra ):
    if a.table == "stage2":
        run( [ PY, os.path.join( HERE, "replay", "s2sim.py" ), a.off, a.featdir, a.models, a.rows, a.ids, a.out ] + extra )
    elif a.table == "ltr":
        cmd = [ PY, os.path.join( REPO, "bench", "ltr", "lcurve.py" ), a.data, a.out + ".json", "--seed", str( a.seed ), "--sizes", "0", "--models", "large" ]
        if a.train_data:
            cmd += [ "--train-data", a.train_data, "--train-rows", a.train_rows, "--train-both" ]
        run( cmd + extra, env=dict( COMPARE_ROWS=os.path.abspath( a.rows ) ) if a.rows else None )
        a.out = a.out + ".json"
    else:
        sys.exit( "pipeline.py cv: the given table's CV is given/given_eval.py (cv mode), run with its pre-registered configs" )
    report( f"{a.table} cv result {os.path.relpath( a.out )}", sha_file( a.out ), None )


def main():
    argv = sys.argv[1:]
    extra = argv[argv.index( "--" ) + 1:] if "--" in argv else []
    argv = argv[:argv.index( "--" )] if "--" in argv else argv
    ap = argparse.ArgumentParser( description="ripwire learned tables: mine -> dump -> train -> cv -> header -> verify (see TRAINING.md)" )
    sp = ap.add_subparsers( dest="stage", required=True )
    sp.add_parser( "verify" )
    p = sp.add_parser( "header" ); p.add_argument( "--table", required=True, choices=TABLES ); p.add_argument( "--model" ); p.add_argument( "--out" )
    p = sp.add_parser( "ids" ); p.add_argument( "--set", required=True, choices=( "tune", "dev", "fresh253", "fresh2" ) ); p.add_argument( "--out", required=True )
    p = sp.add_parser( "mine" ); p.add_argument( "--set", required=True ); p.add_argument( "--rows" )
    p.add_argument( "--plan", action="store_true" ); p.add_argument( "--run", action="store_true" ); p.add_argument( "--lock", action="store_true" )
    p.add_argument( "--binary" ); p.add_argument( "--given-binary" )
    p = sp.add_parser( "dump" )
    for k in ( "--binary", "--ids", "--featdir", "--langs", "--given-binary" ):
        p.add_argument( k )
    p.add_argument( "--table", required=True, choices=tuple( TABLES ) + ( "ml", ) ); p.add_argument( "--frozen" ); p.add_argument( "--rows-name", default="rows_czlll__Loc-Bench_V1_test_560.json" )
    p.add_argument( "--out" ); p.add_argument( "--n", type=int ); p.add_argument( "--query-chars", type=int ); p.add_argument( "--jobs", type=int, default=3 )
    p.add_argument( "--npz" ); p.add_argument( "--rows" )
    p = sp.add_parser( "pooled" ); p.add_argument( "--model" )
    p = sp.add_parser( "refit" ); p.add_argument( "--model" )
    p = sp.add_parser( "title" ); p.add_argument( "--model" )
    p = sp.add_parser( "train" ); p.add_argument( "--table", required=True, choices=tuple( TABLES ) + ( "pooled", "refit", "title" ) )
    p.add_argument( "--out", required=True )
    p.add_argument( "--work" ); p.add_argument( "--redump-out" ); p.add_argument( "--redump-bin" ); p.add_argument( "--side" )
    for k in ( "--featdir", "--ext", "--rows", "--data", "--extra-data", "--extra-rows" ):
        p.add_argument( k )
    p = sp.add_parser( "cv" ); p.add_argument( "--table", required=True, choices=TABLES ); p.add_argument( "--out", required=True )
    for k in ( "--off", "--featdir", "--models", "--rows", "--ids", "--data", "--train-data", "--train-rows" ):
        p.add_argument( k )
    p.add_argument( "--seed", type=int, default=1 )
    a = ap.parse_args( argv )
    sys.path.insert( 0, HERE )
    print( f"# pipeline.py {a.stage}" + ( f" --table {a.table}" if getattr( a, "table", None ) else "" ) )
    if a.stage == "verify":
        verify( a )
    elif a.stage == "header":
        header( a.table, a.model, a.out )
    elif a.stage in LOCKED:
        locked_table( a.stage, a.model )
    elif a.stage == "ids":
        ids( a )
    elif a.stage == "mine":
        mine( a )
    else:
        { "dump": ml_dump if getattr( a, "table", None ) == "ml" else dump, "train": train, "cv": cv }[a.stage]( a, extra )
    sys.exit( 1 if FAILS else 0 )


if __name__ == "__main__":
    main()
