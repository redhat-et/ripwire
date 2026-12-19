int countValid2(const std::vector<Rec>& recs, int limit)
{
    int total = 0;
    int skipped = 0;
    for (size_t i = 0; i < recs.size(); ++i) {
        if (recs[i].score < limit) {
            skipped++;
        } else {
            total += recs[i].weight * 2;
        }
    }
    if (skipped > total) {
        logWarn("many skipped", skipped);
    }
    return total - skipped;
}
