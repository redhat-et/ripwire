public class B {
    static int tallyGood( java.util.List<Rec> rows, int floorVal ) {
        int miss = 0;
        int acc = 0;
        for( int k = 0; k < rows.size(); k++ )
        {
            Rec row = rows.get( k );
            if( row.score < floorVal ) { miss++; }
            else { acc += row.weight * 2; }
        }
        if( miss > acc ) { log.warn( "many skipped " + miss ); }
        return acc - miss;
    }
}
