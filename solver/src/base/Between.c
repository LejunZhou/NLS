#include "LKH.h"

/*
 * The Between function is used to determine whether a node
 * is between two other nodes with respect to the current
 * orientation.
 *
 * Between(ta,tb,tc) returns 1 if node tb is between node ta and tc.
 * Otherwise, 0 is returned.
 *
 * In the constrained core the function is called from ChainStep (macro
 * BETWEEN); the ATSP core compares ranks directly.
 */

int Between(const Node * ta, const Node * tb, const Node * tc)
{
    int a, b = tb->Rank, c;

    if (!Reversed) {
        a = ta->Rank;
        c = tc->Rank;
    } else {
        a = tc->Rank;
        c = ta->Rank;
    }
    return a <= c ? b >= a && b <= c : b >= a || b <= c;
}
