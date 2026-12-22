#pragma once
// explainmodel.h — --explain-model[=stage2|ltr]: a learned table compiled into this binary, printed whole (learnedtrees.h
// renderLearnedTreesXml): its header facts, every feature with what it measures and how much it moves, then every tree as nested
// if/else. Like --version and --legend-dict it is answered wherever it stands and nothing else runs (main.cpp answerExplainModel).
// A new learned table joins by adding its name to kExplainModelTables and its LearnedTrees + LearnedTreesInfo below.
#include "forltrrerank.h"   // the LTR rerank's compiled table (ltrmodel_gen.h) and its feature names
#include "forstage2learn.h" // stage 2's compiled table, feature names and meanings
#include "learnedtrees.h"

#include <array>
#include <format>
#include <string>
#include <string_view>

namespace rw
{
inline constexpr std::array<std::string_view, 2> kExplainModelTables = { "stage2", "ltr" };   // the first is the bare flag's

// The document for one table of kExplainModelTables (the caller validated the name).
inline std::string explainModelXml( std::string_view table )
{
    if( table == "ltr" )
    {
        return renderLearnedTreesXml( LearnedTreesInfo { .table        = "ltr",
                                                         .schema       = kLtrModelSchema,   // the runtime table format RIPWIRE_LTR_MODEL loads
                                                         .digest       = ltrmodel::kLtrModelDigest,
                                                         .trainingNote = "trained from bench/ltr/pooled/model_pooled.json (the compiled default since 2026-12-18); recorded in "
                                                                         "the header comment of src/ltrmodel_gen.h (bench/ltr/gen_header.py)",
                                                         .names        = kLtrFeatureNames,
                                                         .meanings     = {},
                                                         .extraAttrs   = std::format( " head_rows=\"{}\"", ltrmodel::kLtrRerankRows ),
                                                         .extraLegend  = "head_rows= the leading rows the rerank reorders among themselves",
                                                         .offSwitch    = "RIPWIRE_LTR=0",
                                                         .swapSwitch   = "RIPWIRE_LTR_MODEL" },
                                      learnedTreesFrom( std::uint32_t( ltrmodel::kLtrLeafShift ), ltrmodel::kLtrInitFeature, ltrmodel::kLtrInitWeightFixed,
                                                        ltrmodel::kLtrRoot, ltrmodel::kLtrFeature, ltrmodel::kLtrThreshold, ltrmodel::kLtrLeft,
                                                        ltrmodel::kLtrRight, ltrmodel::kLtrLeaf ) );   // the LTR arrays, widened, values unchanged
    }
    return renderLearnedTreesXml( LearnedTreesInfo { .table        = "stage2",
                                                     .schema       = kStage2ModelSchema,
                                                     .digest       = stage2model::kStage2ModelDigest,
                                                     .trainingNote = stage2model::kStage2TrainingNote,
                                                     .names        = std::span( kStage2FeatNames ).first( stage2model::kStage2FeatureCountTrained ),
                                                     .meanings     = std::span( kStage2FeatMeanings ).first( stage2model::kStage2FeatureCountTrained ),
                                                     .extraAttrs   = std::format( " head_rows=\"{}\" top_files=\"{}\"", stage2model::kStage2HeadRowsTrained,
                                                                                  stage2model::kStage2TopFilesTrained ),
                                                     .extraLegend  = "head_rows= and top_files= the neighbourhood the pass scores (the leading rows, and every "
                                                                     "function of the leading files)",
                                                     .offSwitch    = "RIPWIRE_STAGE2=0",
                                                     .swapSwitch   = "RIPWIRE_STAGE2_MODEL" },
                                  stage2CompiledTrees() );
}
} // namespace rw
