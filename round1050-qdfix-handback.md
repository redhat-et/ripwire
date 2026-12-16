# round1050 qd-range fix hand-back

Tree: /Users/rna/ripwire-scratch/py935-r1, HEAD 036b9b5f8, uncommitted (no commit, no push).
Build: llvm@21, plain, `-j 1`, incremental.

## Change
`src/graph.h` only. The `import x` module-var collection and the `x.f()` callee scan moved out of
`addPythonLookupNames` into a new helper `addPythonModuleCalleeNames( ing, names )`, placed directly above it.
The parent now ends with one call to the helper. The loop bodies are moved verbatim.

```diff
diff --git a/src/graph.h b/src/graph.h
index 79571ccb6..45c230776 100644
--- a/src/graph.h
+++ b/src/graph.h
@@ -3180,6 +3180,32 @@ inline HashMap<std::string, char> pythonBaseClauseNames( const IngestResult& ing
     return names;
 }
 
+// Issue #935: the called name of every `x.f()` whose receiver x a Python file binds by `import x` (a module), added to `names`
+inline void addPythonModuleCalleeNames( const IngestResult& ing, HashMap<std::string, char>& names )
+{
+    HashMap<std::string, char> moduleVars;   // "<fileId>#x" for each `import x` of a Python file
+    std::string                key;
+    const auto                 keyOf = [ &key ]( std::uint32_t fileId, std::string_view var ) -> const std::string&
+    {
+        key.clear();  Narrower::appendUint( key, fileId );  key.push_back( '#' );  key.append( var );
+        return key;
+    };
+    for( const Binding& b : ing.bindings )
+    {
+        if( b.kind == LocalBindKind::Import && b.importedName == "module" && !b.var.empty() && b.fileId < ing.files.size() && isPythonSourcePath( rootRelPath( ing, b.fileId ) ) )
+        {
+            moduleVars.try_emplace( keyOf( b.fileId, b.var ), '\0' );
+        }
+    }
+    for( const Reference& r : ing.references )
+    {
+        if( r.role == RefRole::Call && r.recv == RecvKind::NamedVar && !r.recvVar.empty() && r.fileId < ing.files.size() && moduleVars.contains( keyOf( r.fileId, r.recvVar ) ) )
+        {
+            names.try_emplace( r.calleeName, '\0' );
+        }
+    }
+}
+
 // the names a base clause is LOOKED UP under in another file, beyond the clause's first name: a qualified clause's own name (`q.Base`:
 // Base, what a re-export chain hops by) and the member an aliased import of a first name renames (`from pkg.x import a as q`: a, the name
 // pkg's __init__ may bind). pythonReexportChain and pythonImportedBases read the bindings of exactly these (a renamed hop, a package
@@ -3208,27 +3234,7 @@ inline void addPythonLookupNames( const IngestResult& ing, HashMap<std::string,
             names.try_emplace( std::string( member ), '\0' );
         }
     }
-    HashMap<std::string, char> moduleVars;   // "<fileId>#x" for each `import x` of a Python file
-    std::string                key;
-    const auto                 keyOf = [ &key ]( std::uint32_t fileId, std::string_view var ) -> const std::string&
-    {
-        key.clear();  Narrower::appendUint( key, fileId );  key.push_back( '#' );  key.append( var );
-        return key;
-    };
-    for( const Binding& b : ing.bindings )
-    {
-        if( b.kind == LocalBindKind::Import && b.importedName == "module" && !b.var.empty() && b.fileId < ing.files.size() && isPythonSourcePath( rootRelPath( ing, b.fileId ) ) )
-        {
-            moduleVars.try_emplace( keyOf( b.fileId, b.var ), '\0' );
-        }
-    }
-    for( const Reference& r : ing.references )
-    {
-        if( r.role == RefRole::Call && r.recv == RecvKind::NamedVar && !r.recvVar.empty() && r.fileId < ing.files.size() && moduleVars.contains( keyOf( r.fileId, r.recvVar ) ) )
-        {
-            names.try_emplace( r.calleeName, '\0' );
-        }
-    }
+    addPythonModuleCalleeNames( ing, names );
 }
 
 // IMPORT-PROVED-SPLITS / PY-IMPORT-PINS: the name of every plain `from m import C` in a Python file whose C names Python classes or functions in two or more files
```

## quality-delta (working tree vs HEAD)
`ripwire . --quality-delta --show-stale`: rc 0, `gating="0"`, `regressions="1"`, `minor="1"`, `new-symbol="0"`.
- `<improved>`: `complexity src/graph.h::rw::addPythonLookupNames was=19 now=11` (the gating row is gone).
- The one regression is minor and never gates: `short-horizon-churn addPythonLookupNames was=0 now=34 sev=minor churn=self`.
  It appears because the function body was edited again within the churn window.
- The helper produced no row of its own. Its complexity is below every bar.
- `verdict v="warn"`, which comes from untested/unchecked callers, not from a gating row.
- Baseline here is HEAD, which already holds the 19, so 19→11 is HEAD vs working tree. That matches the original 11.

## Gates
- `test/pyreexportcheck.sh`: ALL PASS (including two-hop chains, `__getattr__`, and the `globals()` write; warm == cold == --no-cache; deterministic).
- `test/pymodcallsitescheck.sh`: PASS.
- `test/pymodulealiascheck.sh` was not completed. It builds a HEAD comparison binary through `test/lib/headbinlib.sh`, and that
  build hit the 15 min tool timeout. I killed it. pymodcallsitescheck stands as the neighbour sanity gate.
