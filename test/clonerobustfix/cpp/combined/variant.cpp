int tallyGood( const std::vector<Rec>& rows, int floorVal ) {
    int miss = 0;
    int acc = 0;
    for( size_t k = 0; k < rows.size(); ++k )
    {
        const Rec& row = rows[k];
        if( row.score < floorVal ) { miss++; }
        else { acc += row.weight * 2; }
    }
    if( miss > acc ) { logWarn( "many skipped", miss ); }
    return acc - miss;
}
