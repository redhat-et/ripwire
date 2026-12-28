// test/stdreceivercheck.sh (lane ATOMIC-EDGE, issue #1117): the in-tree namesakes. FxNotedModel's store / load / exchange / lock
// are also members of std::atomic / std::mutex / std::optional, and none of those names is in the std-member name table.
#pragma once
class FxNotedModel
{
public:
    void store( int id ) { m_id = id; }
    int  load() { return m_id; }
    int  exchange( int id ) { const int was = m_id; m_id = id; return was; }
    void lock() {}
    int  value() const { return m_id; }
private:
    int m_id = 0;
};
