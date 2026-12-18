int tallyGood(const std::vector<Rec>& rows, int floorVal)
{
    int acc = 0;
    int miss = 0;
    for (size_t k = 0; k < rows.size(); ++k) {
        if (rows[k].score >= floorVal) {
            acc += rows[k].weight * 2;
        } else {
            miss++;
        }
    }
    if (miss > acc) {
        logWarn("many skipped", miss);
    }
    return acc - miss;
}
