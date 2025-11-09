#include <assert.h>
#include <string.h>
#include <stdlib.h>
#include "zset.h"
#include "common.h"

// Helper to create a new ZNode
static ZNode *znode_new(const char *name, size_t len, double score) {
    ZNode *node = (ZNode *)malloc(sizeof(ZNode) + len);
    assert(node);
    avl_init(&node->avl_node);
    node->score = score;
    node->len = len;
    memcpy(&node->name[0], name, len);
    node->hmap_node.hcode = str_hash((uint8_t *)name, len);
    return node;
}

// Helper to compare two ZNodes for the AVL tree.
// Compares by score first, then by name as a tie-breaker.
static int znode_cmp(const ZNode *lhs, const ZNode *rhs) {
    if (lhs->score != rhs->score) {
        return lhs->score < rhs->score ? -1 : 1;
    }
    int rv = memcmp(lhs->name, rhs->name, lhs->len < rhs->len ? lhs->len : rhs->len);
    if (rv != 0) {
        return rv;
    }
    return (int)lhs->len - (int)rhs->len;
}

// Helper for hash table key comparison
static bool znode_eq(HNode *node, HNode *key) {
    ZNode *znode = container_of(node, ZNode, hmap_node);
    ZNode *zkey = container_of(key, ZNode, hmap_node);
    if (znode->len != zkey->len) {
        return false;
    }
    return 0 == memcmp(znode->name, zkey->name, znode->len);
}

// Find a node by name
ZNode *zset_lookup(ZSet *zset, const char *name, size_t len) {
    if (!zset->tree) {
        return NULL;
    }
    ZNode *key = znode_new(name, len, 0);
    HNode *found = hm_lookup(&zset->hmap, &key->hmap_node, &znode_eq);
    free(key);
    return found ? container_of(found, ZNode, hmap_node) : NULL;
}


// Delete a node from the zset
ZNode *zset_delete(ZSet *zset, ZNode *node) {
    // remove from the hash table
    HNode *found = hm_delete(&zset->hmap, &node->hmap_node, &znode_eq);
    assert(found == &node->hmap_node);
    // remove from the AVL tree
    zset->tree = avl_del(&node->avl_node);
    return node;
}

// Add or update a node
bool zset_insert(ZSet *zset, const char *name, size_t len, double score) {
    ZNode *node = zset_lookup(zset, name, len);
    if (node) { // Update existing node
        if (node->score == score) {
            return false; // score is the same, no update needed
        }
        zset_delete(zset, node);
        free(node);
    }

    // Insert new node
    node = znode_new(name, len, score);

    // Insert into hash table
    hm_insert(&zset->hmap, &node->hmap_node);

    // Insert into AVL tree
    if (!zset->tree) {
        zset->tree = &node->avl_node;
        return true;
    }

    AVLNode *cur = zset->tree;
    while (true) {
        ZNode *cur_znode = container_of(cur, ZNode, avl_node);
        int cmp = znode_cmp(node, cur_znode);
        if (cmp < 0) {
            if (!cur->left) {
                cur->left = &node->avl_node;
                node->avl_node.parent = cur;
                break;
            }
            cur = cur->left;
        } else {
            if (!cur->right) {
                cur->right = &node->avl_node;
                node->avl_node.parent = cur;
                break;
            }
            cur = cur->right;
        }
    }
    zset->tree = avl_fix(&node->avl_node);
    return true;
}

// Find the first node with a score >= given score and name >= given name
ZNode *zset_seekge(ZSet *zset, double score, const char *name, size_t len) {
    if (!zset->tree) {
        return NULL;
    }

    // CORRECTED: Allocate a temporary key on the heap to perform the comparison
    ZNode *key = znode_new(name, len, score);

    AVLNode *cur = zset->tree;
    AVLNode *res = NULL;
    while (cur) {
        ZNode *cur_znode = container_of(cur, ZNode, avl_node);
        if (znode_cmp(key, cur_znode) <= 0) {
            res = cur;
            cur = cur->left;
        } else {
            cur = cur->right;
        }
    }
    
    free(key); // Free the temporary key
    return res ? container_of(res, ZNode, avl_node) : NULL;
}


// Get a node by its offset from the current node in the sorted order
ZNode *znode_offset(ZNode *node, int64_t offset) {
    if (!node) {
        return NULL;
    }
    AVLNode *result_avl = avl_offset(&node->avl_node, offset);
    return result_avl ? container_of(result_avl, ZNode, avl_node) : NULL;
}

// Callback for clearing the zset
static bool clear_cb(HNode *node, void *arg) {
    (void)arg;
    free(container_of(node, ZNode, hmap_node));
    return true;
}

// Clear the entire zset
void zset_clear(ZSet *zset) {
    hm_foreach(&zset->hmap, &clear_cb, NULL);
    hm_clear(&zset->hmap);
    zset->tree = NULL;
}