#pragma once
// filetext.h — THE per-answer file-text reader (HOP-CONTEXT-1, 2026-11-04).
//
// Every verb that prints text out of an indexed file (a signature, a call line, a body) reads the file once per answer
// and keeps it for the rest of that answer. Six near-identical `contentOf` lambdas did that before this file (serialize.h
// x4, mcpverbs.h packConnect, eval.h); this is the one reader the hop record (hoprecord.h) and packConnect read through,
// and the one every remaining copy moves onto (reports/hop-context.md Follow-ons).
//
// It answers three things the lambdas could not:
//   * readable or not — `text()` is nullptr when the file could not be opened, so "could not read" is never "empty file";
//   * changed since indexing — `stale()` compares the bytes just read against the CONTENT HASH the crawl recorded for
//     that file (IngestResult::fileContentHash, REVISION-WITNESS). It was a LENGTH compare until the seam below was
//     closed, and a length compare does not see a same-length edit: an arity change, a renamed parameter, a swapped
//     identifier. Those are exactly the edits that leave the recorded offsets in bounds and therefore sliceable, so a
//     length compare let the worst case through. When no hash was recorded (0 — a lean IngestResult, a file the crawl
//     never read) it falls back to the length, and when neither witness exists it claims nothing;
//   * where a line starts — `lineStarts()` is built once per file on first ask, never by rescanning from byte 0 per site.
// Entries are heap-held, so a reference handed out stays valid while later files are read (ankerl's map moves its values
// on rehash, which the lambdas' `return contents.emplace(...)->second` relied on not happening).

#include "ingest.h"            // canonicalCrawlRoot / crawlPathStaysInRoot — the crawl's own root boundary, re-checked at read
#include "model.h"
#include "infra/ownedfile.h"   // OwnedFile — the stream is owned before any other line runs
#include "infra/hashutil.h"   // fnv1a64 + kFnv1aLegacySeed64 — the SAME bits ingest records as a file's content hash

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace rw
{

// REVISION-WITNESS (card REVISION-GATE) — the ONE place a re-read file's bytes are compared with the revision the index
// extracted its facts from. ingest() stores each symbol's BYTE OFFSETS and every text-serving verb re-reads the file to
// slice them; the guard at those slices was a BOUNDS check, which a foreign region of a same-or-larger file passes, so
// an answer could carry revision A's name and line beside revision B's signature with nothing disclosed and exit 0
// (test/revisiongatecheck.sh arm (d) is the standing proof; the captured instance was an ordinary `--for` answer).
//
// The witness is strongest-first, and says so rather than silently weakening:
//   * a recorded content hash (IngestResult::fileContentHash) — exact: any edit at all is seen;
//   * else the parsed byte LENGTH (FileHealth::fileBytes) — partial: a same-length edit is invisible to it. This is the
//     pre-REVISION-WITNESS behaviour and it is kept for a lean or stub IngestResult, which records no hash;
//   * else true — NO witness exists, so no claim is made either way. A caller may not read `true` as "verified".
inline bool indexRevisionMatches( const IngestResult& ing, std::uint32_t fid, std::string_view bytes )
{
    if( fid < ing.fileContentHash.size() && ing.fileContentHash[ fid ] != 0 )
    {
        // The same bits ingest_cache.h's contentHash64 records: FNV-1a-64 on the STORED seed. It is a cache KEY and must
        // not move, so this comparison names the seed explicitly instead of reaching for arch.h's own fnv1a64 basis.
        return hashutil::fnv1a64( bytes, hashutil::kFnv1aLegacySeed64 ) == ing.fileContentHash[ fid ];
    }
    if( fid < ing.fileHealth.size() && ing.fileHealth[ fid ].fileBytes != 0 )
    {
        return std::size_t( ing.fileHealth[ fid ].fileBytes ) == bytes.size();
    }
    return true;
}

// Make a just-read buffer safe to slice INDEX offsets out of: keep it when it is still the indexed revision, CLEAR it
// when it is not, and return whether it was kept. Clearing is the honest answer and it is also the mechanical one: every
// slice site already refuses a span that runs past the end (`b <= src.size()`), so an emptied buffer makes each of them
// omit its text rather than serve a foreign region — no per-site edit that a later site could forget to copy. `changed`
// counts the files omitted, for the answer's own disclosure: an omission the reader cannot see is a silent wrong answer,
// not a safe one.
inline bool keepIfIndexRevision( const IngestResult& ing, std::uint32_t fid, std::string& bytes, std::size_t* changed )
{
    if( indexRevisionMatches( ing, fid, bytes ) )
    {
        return true;
    }
    bytes.clear();
    bytes.shrink_to_fit();
    if( changed != nullptr )
    {
        ++*changed;
    }
    return false;
}

class FileTextCache
{
public:
    explicit FileTextCache( const IngestResult& ing ) : ing_( ing ) {}

    // The file's bytes, or nullptr when it could not be read (gone, permission, not a file).
    const std::string* text( std::uint32_t fid )
    {
        const Entry& e = entry( fid );
        return e.ok ? &e.text : nullptr;
    }

    // The legacy contentOf contract: the bytes, or "" when unreadable (the reader then finds no span inside it).
    const std::string& contentOf( std::uint32_t fid ) { return entry( fid ).text; }

    // True when the file was read and its bytes are NOT the revision the index took its offsets from: every byte offset
    // and line number stored for it addresses a different file, so nothing sliced out of these bytes may be served under
    // an indexed symbol's name. False when unreadable (text() says that) and false when no witness was recorded, which
    // is "nothing is claimed", never "verified".
    bool stale( std::uint32_t fid )
    {
        const Entry& e = entry( fid );
        return e.ok && !e.revOk;
    }

    // Byte offset of each line's first byte (line 1 at [0]); empty when unreadable. Built once per file.
    std::span<const std::uint32_t> lineStarts( std::uint32_t fid )
    {
        Entry& e = entry( fid );
        if( e.ok && !e.linesBuilt )
        {
            e.lines.push_back( 0 );
            for( std::size_t i = 0; i < e.text.size(); ++i )
            {
                if( e.text[i] == '\n' && i + 1 < e.text.size() )
                {
                    e.lines.push_back( std::uint32_t( i + 1 ) );
                }
            }
            e.linesBuilt = true;
        }
        return e.lines;
    }

    std::size_t filesRead() const noexcept { return reads_; }

private:
    struct Entry
    {
        std::string                text;
        std::vector<std::uint32_t> lines;
        bool                       ok         = false;
        bool                       linesBuilt = false;
        // Taken ONCE, on the bytes as they came off disk, before any test fault rewrites them: whether this is still the
        // revision the index drew its offsets from. Per-call re-hashing would also charge every stale() ask for a pass
        // over the file, and stale() is asked per row.
        bool                       revOk      = true;
    };

    Entry& entry( std::uint32_t fid )
    {
        if( const auto it = cache_.find( fid ); it != cache_.end() )
        {
            return *it->second;
        }
        auto e = std::make_unique<Entry>();
        if( fid < ing_.files.size() )
        {
            ++reads_;
            // §SEC1 at read time (CodeRabbit #535): the crawl refused a symlink out of the root, but a file replaced by one
            // after the crawl would be opened here; its resolved path must still sit inside the root, else it is unreadable
            // (fail closed). Same check, same realpath race as the crawl's own (ingest.h crawlPathStaysInRoot).
            const std::string& path = diskPath( ing_, fid );
            const std::string* root = rootRealOf( fid );
            if( root != nullptr && !crawlPathStaysInRoot( path, *root ) )
            {
                testFault( fid, *e );
                return *cache_.emplace( fid, std::move( e ) ).first->second;
            }
            if( OwnedFile in = openOwnedFile( path.c_str(), "rb" ) )
            {
                char        b[ 4096 ];
                std::size_t n = 0;
                bool        err = false;
                while( ( n = std::fread( b, 1, sizeof( b ), in.file ) ) > 0 )
                {
                    e->text.append( b, n );
                }
                err = std::ferror( in.file ) != 0;
                err = !in.close() || err;
                e->ok = !err;
                if( err )
                {
                    e->text.clear();   // a failed read is unreadable, never a short file
                }
                else
                {
                    // REVISION-WITNESS, taken here and nowhere else: on the bytes as read, before testFault rewrites
                    // them, so each test hook states which property it breaks instead of breaking one by accident.
                    e->revOk = indexRevisionMatches( ing_, fid, e->text );
                }
            }
        }
        testFault( fid, *e );
        return *cache_.emplace( fid, std::move( e ) ).first->second;
    }

    // The canonical root a file was crawled under: the multi-root merge's own realpath, else the single crawl root resolved
    // once per answer; nullptr when the index names no root (an ingest built without one): nothing to check against.
    const std::string* rootRealOf( std::uint32_t fid )
    {
        if( !ing_.realPaths.empty() )
        {
            return fid < ing_.fileRoot.size() && ing_.fileRoot[ fid ] < ing_.rootReals.size() ? &ing_.rootReals[ ing_.fileRoot[ fid ] ] : nullptr;
        }
        if( !rootReal_ )
        {
            // test hook (hopcontextcheck arm 11): the root the read is checked against, as if the crawl root were elsewhere, so
            // every indexed file resolves outside it — the shape of a file swapped for an out-of-root link after the crawl,
            // which no single-process run can stage (the CLI crawls in the same run; MCP re-stats every file per request)
            const char* const moved = std::getenv( "RIPWIRE_TEST_FILETEXT_ROOT" );
            if( moved == nullptr && ing_.crawlRoot.empty() )
            {
                return nullptr;
            }
            rootReal_ = canonicalCrawlRoot( moved != nullptr ? std::string_view( moved ) : std::string_view( ing_.crawlRoot ) );
        }
        return &*rootReal_;
    }

    // Test faults (test/hopcontextcheck.sh arm 3; no child process is involved, so a PATH shim cannot reach this read): a file
    // whose path contains RIPWIRE_TEST_FILETEXT_UNREAD reads as unreadable; one containing RIPWIRE_TEST_FILETEXT_EDITED reads
    // with two lines inserted at its top, as if edited after the crawl (every stored offset and line below now points elsewhere);
    // one containing RIPWIRE_TEST_FILETEXT_BLANKED keeps its length and lines with every other byte '#' (a site whose text no
    // longer spells its callee: the macro-expanded shape, which no fixture grammar produces on its own).
    void testFault( std::uint32_t fid, Entry& e ) const
    {
        const std::string_view path = fid < ing_.files.size() ? std::string_view( ing_.files[ fid ] ) : std::string_view();
        const char* const      un   = std::getenv( "RIPWIRE_TEST_FILETEXT_UNREAD" );
        const char* const      ed   = std::getenv( "RIPWIRE_TEST_FILETEXT_EDITED" );
        const char* const      bl   = std::getenv( "RIPWIRE_TEST_FILETEXT_BLANKED" );
        if( un != nullptr && *un != '\0' && path.find( un ) != std::string_view::npos )
        {
            e.ok = false;
            e.text.clear();
        }
        else if( e.ok && ed != nullptr && *ed != '\0' && path.find( ed ) != std::string_view::npos )
        {
            e.text.insert( 0, "// edited\n// after the crawl\n" );
            e.revOk = false;   // what this fault SIMULATES, stated: these bytes are not the indexed revision. It held
                               // before only because the insertion also moved the length, which the BLANKED fault below
                               // deliberately does not — and that one must stay NOT stale (a current file whose text
                               // spells nothing, the macro-expanded shape), so neither may ride on the other's side effect.
        }
        else if( e.ok && bl != nullptr && *bl != '\0' && path.find( bl ) != std::string_view::npos )
        {
            for( char& c : e.text )   // same length, same lines, no identifier left: a site whose text spells nothing
            {
                c = c == '\n' ? c : '#';
            }
        }
    }

    const IngestResult&                          ing_;
    HashMap<std::uint32_t, std::unique_ptr<Entry>> cache_;
    std::size_t                                  reads_ = 0;
    std::optional<std::string>                   rootReal_;
};

// The `contentOf` the text-serving verbs ask, with the revision check folded into the contract they already had: the
// file's bytes when they are still the revision the index drew its offsets from, and the EMPTY string when they are not.
//
// Four near-identical hand-rolled lambdas in serialize.h read files this way (packCandidates, packBodies, packHops,
// estimateExpandBodyTokens) plus one in eval.h, each with its own fopen loop, no revision check, no §SEC1 root re-check
// and no way to tell a failed read from an empty file. They are this class now. "" is the answer each of them already
// handled — every slice site refuses a span past the end of its buffer — so a foreign revision omits its text instead of
// serving a region of a file that no longer exists, and `changedFiles()` is what the answer discloses so the omission is
// visible rather than silent.
class IndexRevisionText
{
public:
    explicit IndexRevisionText( const IngestResult& ing ) : texts_( ing ) {}

    const std::string& contentOf( std::uint32_t fid )
    {
        if( texts_.stale( fid ) )
        {
            changed_.insert( fid );
            return none_;
        }
        return texts_.contentOf( fid );
    }

    // Files read for this answer whose bytes were NOT the indexed revision, so their text was omitted. Distinct files,
    // not sites: one changed file omits every row that would have been sliced out of it, and the reader is owed the
    // count of files it can no longer see text from, which is also the count that cannot grow with the row cap.
    //
    // This is the WHOLE public surface on purpose. A filesRead() and a texts() escape hatch were written here and
    // deleted the same hour, unused: --quality-delta called them dead code and was right. The wrapped cache is reachable
    // by constructing one directly where a verb genuinely needs stale() or lineStarts().
    std::size_t changedFiles() const noexcept { return changed_.size(); }

private:
    FileTextCache          texts_;
    HashSet<std::uint32_t> changed_;
    const std::string      none_;
};

}   // namespace rw
