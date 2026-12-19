#pragma once
// rankcorr.h — rank statistics over per-item integer measurements: midranks, competition ranks and Spearman's rho.
//
// Why it exists (R14/Q1, research survey 2026-12-18). Size absorbs many quality signals once it is controlled for, and
// the evidence is not one-sided (a code-structure model beat change volume in one industrial study), so --hotspots does
// not pick a winner: it prints the churn-only and size-only SIBLING rankings beside complexity x churn, and the rank
// correlation between them, so a reader can see when the headline ranking is mostly a size or a churn ranking.
//
// Determinism. Every ordering breaks ties by the item index, and every sum runs in index order, so the same
// inputs give the same bytes on every machine. Ties take the AVERAGE of the ranks they span (midranks), the standard
// convention for Spearman's rho with ties; the competition rank (1 + the number strictly greater) is the integer a
// reader can compare across rows.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "infra/Diagnostics.h"   // EXPECTS

namespace rw::rankcorr
{

// Item indices ordered by value, largest first; equal values by index, ascending (a total order, so two runs cannot
// disagree). THE descending index ranking: eval.h's rankFiles (float file scores) and skilleval.h's rankCandidates
// (double routing scores) delegate here, each at its own precision, so the comparator exists once.
template< class Values >   // any sized, indexable sequence: a std::vector, a std::span
inline std::vector<std::uint32_t> orderDesc( const Values& values )
{
    std::vector<std::uint32_t> order( values.size() );
    for( std::uint32_t f = 0; f < values.size(); ++f )
    {
        order[f] = f;
    }
    std::sort( order.begin(), order.end(),
               [ & ]( std::uint32_t a, std::uint32_t b ) { return values[a] != values[b] ? values[a] > values[b] : a < b; } );
    return order;
}

// 1-based midranks in DESCENDING order: the largest value has rank 1, and a run of k equal values shares the mean of
// the k ranks it spans.
inline std::vector<double> midranksDesc( const std::vector<std::uint64_t>& values )
{
    const std::vector<std::uint32_t> idx = orderDesc( values );
    std::vector<double>              rank( values.size(), 0.0 );
    const std::ptrdiff_t             n = std::ssize( idx );
    for( std::ptrdiff_t runBegin = 0; runBegin < n; )
    {
        std::ptrdiff_t runEnd = runBegin + 1;
        while( runEnd < n && values[ idx[runEnd] ] == values[ idx[runBegin] ] )
        {
            ++runEnd;
        }
        const double mid = double( runBegin + 1 + runEnd ) / 2.0;   // mean of the 1-based ranks runBegin+1 .. runEnd
        for( std::ptrdiff_t k = runBegin; k < runEnd; ++k )
        {
            rank[ idx[k] ] = mid;
        }
        runBegin = runEnd;
    }
    return rank;
}

// 1-based competition ranks in DESCENDING order: 1 + the number of items strictly greater. Ties share the best rank.
inline std::vector<std::uint32_t> competitionRanksDesc( const std::vector<std::uint64_t>& values )
{
    const std::vector<std::uint32_t> idx = orderDesc( values );
    std::vector<std::uint32_t>       rank( values.size(), 0 );
    for( std::size_t k = 0; k < idx.size(); ++k )
    {
        const bool tiesPrevious = k > 0 && values[ idx[k] ] == values[ idx[k - 1] ];
        rank[ idx[k] ]          = tiesPrevious ? rank[ idx[k - 1] ] : std::uint32_t( k + 1 );
    }
    return rank;
}

// Spearman's rho between two measurements of the same items: the Pearson correlation of their midranks. Undefined
// (nullopt) with fewer than 3 items or when either side is constant, because a correlation with no variance on one
// side is not a number. A magnitude below half a hundredth returns exactly 0, so a two-decimal rendering never prints
// "-0.00".
inline std::optional<double> spearman( const std::vector<std::uint64_t>& a, const std::vector<std::uint64_t>& b )
{
    EXPECTS( a.size() == b.size(), "rankcorr::spearman: both measurements must cover the same items" );
    if( a.size() < 3 )
    {
        return std::nullopt;
    }
    const std::vector<double> ra   = midranksDesc( a );
    const std::vector<double> rb   = midranksDesc( b );
    const double              mean = double( a.size() + 1 ) / 2.0;   // midranks of n items always average (n+1)/2
    double                    sab = 0.0, saa = 0.0, sbb = 0.0;
    for( std::size_t i = 0; i < ra.size(); ++i )
    {
        const double da = ra[i] - mean;
        const double db = rb[i] - mean;
        sab += da * db;
        saa += da * da;
        sbb += db * db;
    }
    if( saa <= 0.0 || sbb <= 0.0 )
    {
        return std::nullopt;
    }
    const double rho = std::clamp( sab / std::sqrt( saa * sbb ), -1.0, 1.0 );
    return std::fabs( rho ) < 0.005 ? 0.0 : rho;
}

}   // namespace rw::rankcorr
