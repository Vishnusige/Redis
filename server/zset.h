#pragma once

#include "hashtable.h"
#include "avl.h"

struct ZSet {
    HMap hmap;
    AVLNode *tree = NULL;
};

// A node in the sorted set
struct ZNode {
    HNode hmap_node;
    AVLNode avl_node;
    double score = 0;
    size_t len = 0;
    char name[];
};

// public API
bool zset_insert(ZSet *zset, const char *name, size_t len, double score);
ZNode *zset_lookup(ZSet *zset, const char *name, size_t len);
ZNode *zset_delete(ZSet *zset, ZNode *node);
void zset_clear(ZSet *zset);

// for range queries
ZNode *zset_seekge(ZSet *zset, double score, const char *name, size_t len);
ZNode *znode_offset(ZNode *node, int64_t offset);