# Final Project Design Log
**Author:** <David Welch> · **P2 code used:** <My own> · **P3 code used:** <My own>
**Tools used:** <Claude Ai, utilized to debug, keep my eyes on the larger picture, understand errors that didn't have clear answers.>

     In situation a, p->next = q (unlink), q->prev = p (unlink), and (n->prev = nullptr, n->next = nullptr) (unlink clears n), then n->prev = nullptr (push_front) n->next = h (push_front) h->prev = n (push_front) head_ = n (push_front). tail_ is never touched due to n having a next node.

     In situation b, t->next = nullptr (unlink v), tail_ = t (v had no next), v->prev = v->next = nullptr, map_.erase(v->key), then delete v. The key is read before the delete; the other order is a use-after-free.Next m->prev = nullptr, m->next = head_, head_->prev = m, head_ = m (push_front), finally map_.emplace(key, m).

     Because both situations never walk the list (they use a single hash look up), they only take O(1). 

     top_k is O(n log k) simply because each n item costs a push and pop from a heap the size of k or less than k taking O(k log k) and the reverse being O(k). Thus the total time is O(n log k) which take less time than O(n log n) of going through the whole heap.

     | method | time (ms) |
     | top_k(k=10) | 2.4 |
     | std::sort(full) | 21.3 |

     Sequential IDs cause the memory to act more like a linked list then a tree because each new ID is larger than the one before. It makes the efficiency go from O(log n) to O(n), significantly slower due to a raised number of comparisons. An AVL tree would counteract this by doing rotations upon a change to the tree. 

     | order of insertion | heigth() |
     | in order | 1000 |
     | shuffle | 20 |

     The necessity for the difference between grey and black must differ due to visited/non-visited flags can't tell the difference between the two. Black is meant to signal it finished early whilst grey is meant to indicate you're still on the original path.

     I noticed the linear grew linearly with n (as docs grew so did time) due to a required check of each document every runthrough. The index is about 60 times faster roughly due to only looking for the words in our query along with the top results (k). The larger n gets the longer it will take.

     | documents | index (ms/query) | linear (ms/query) |
     |---|---|---|
     | 100 | 0.019 | 0.96 |
     | 1,000 | 0.085 | 9.72 |
     | 5,000 | 0.405 | 43.8 |

     The default safety chain is really just there to catch honest mistakes or simple slip-ups—it's not a foolproof security wall. It works by checking commands against an allowlist, blocking sketchy substrings, asking for approval on risky stuff, and throttling runaway loops. But it doesn't actually simulate what an allowed program is allowed to do behind the scenes.

     If i had to redo this assignment again, i'd definitely redo the dep graph code. I decided to implement dfs which turned out to be a pain costing lots of head scratching and frustration.