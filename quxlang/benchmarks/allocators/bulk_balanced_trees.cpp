#include "barriers.h"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>

#if defined(USE_MIMALLOC)
#include <mimalloc-new-delete.h>
#endif

/** The key function maps consecutive insertion indices to distinct pseudo-random keys through bijective steps. */
static std::uint64_t bulk_balanced_tree_key(std::uint64_t index)
{
    std::uint64_t value = (index + 1) * UINT64_C(11400714819323198485);
    value = (value ^ (value >> 30)) * UINT64_C(13787848793156543929);
    value = (value ^ (value >> 27)) * UINT64_C(10723151780598845931);
    return value ^ (value >> 31);
}

/**
 * The workload inserts separately allocated nodes into a height-balanced binary search tree in
 * pseudo-random key order and then releases the complete tree in postorder.
 */
template < std::size_t Bytes >
struct bulk_balanced_tree_workload
{
    struct node
    {
        node* left;
        node* right;
        std::uint64_t key;
        std::size_t height;
        std::uint64_t payload[Bytes / 8 - 4];
    };

    static_assert(sizeof(node) == Bytes);

    /** The height of an empty subtree is zero. */
    static std::size_t height(node* tree) { return tree == nullptr ? 0 : tree->height; }

    /** The update function recomputes the height of a node from the heights of its subtrees. */
    static void update(node* tree)
    {
        std::size_t left = height(tree->left);
        std::size_t right = height(tree->right);
        tree->height = (left > right ? left : right) + 1;
    }

    /** The right rotation makes the left child the root of the subtree. */
    static node* rotate_right(node* tree)
    {
        node* pivot = tree->left;
        tree->left = pivot->right;
        pivot->right = tree;
        update(tree);
        update(pivot);
        return pivot;
    }

    /** The left rotation makes the right child the root of the subtree. */
    static node* rotate_left(node* tree)
    {
        node* pivot = tree->right;
        tree->right = pivot->left;
        pivot->left = tree;
        update(tree);
        update(pivot);
        return pivot;
    }

    /** The insertion places a constructed node below the subtree and restores the height balance of the search path. */
    static node* insert(node* tree, node* fresh)
    {
        if (tree == nullptr) { return fresh; }
        if (fresh->key < tree->key) { tree->left = insert(tree->left, fresh); }
        else { tree->right = insert(tree->right, fresh); }
        std::size_t left = height(tree->left);
        std::size_t right = height(tree->right);
        if (left > right + 1)
        {
            if (height(tree->left->left) < height(tree->left->right)) { tree->left = rotate_left(tree->left); }
            return rotate_right(tree);
        }
        if (right > left + 1)
        {
            if (height(tree->right->right) < height(tree->right->left)) { tree->right = rotate_right(tree->right); }
            return rotate_left(tree);
        }
        tree->height = (left > right ? left : right) + 1;
        return tree;
    }

    /** The postorder traversal reads the identity of every node and deletes every node once. */
    static std::uint64_t dispose(node* tree, std::uint64_t& freed)
    {
        if (tree == nullptr) { return 0; }
        std::uint64_t checksum = dispose(tree->left, freed);
        checksum += dispose(tree->right, freed);
        checksum += tree->payload[Bytes / 8 - 5];
        ++freed;
        delete tree;
        return checksum;
    }

    /** Each cycle measures insertion and recursive release separately at a fixed live-node budget. */
    static void run(std::size_t cycles, std::size_t memory)
    {
        std::size_t count = memory / Bytes;
        std::uint64_t inserted_ticks = 0;
        std::uint64_t released_ticks = 0;
        std::uint64_t checksum = 0;
        std::uint64_t freed = 0;
        std::size_t root_height = 0;
        for (std::size_t cycle = 0; cycle < cycles; ++cycle)
        {
            std::uint64_t start = ALLOCATION_TICKS();
            node* root = nullptr;
            for (std::size_t index = 0; index < count; ++index)
            {
                node* fresh = new node{};
                fresh->key = bulk_balanced_tree_key(index);
                fresh->height = 1;
                ALLOCATION_WRITE_WORD(&fresh->payload[Bytes / 8 - 5], index + 1);
                root = insert(root, fresh);
            }
            DO_NOT_OPTIMIZE(root);
            root_height = height(root);
            std::uint64_t inserted = ALLOCATION_TICKS();
            checksum += dispose(root, freed);
            std::uint64_t finished = ALLOCATION_TICKS();
            inserted_ticks += inserted - start;
            released_ticks += finished - inserted;
        }
        std::printf("%llu %llu %llu %llu %llu %llu\n",
                    static_cast< unsigned long long >(inserted_ticks),
                    static_cast< unsigned long long >(released_ticks),
                    static_cast< unsigned long long >(ALLOCATION_FREQUENCY()),
                    static_cast< unsigned long long >(checksum),
                    static_cast< unsigned long long >(freed),
                    static_cast< unsigned long long >(root_height));
    }
};

/** The parser accepts one positive size_t value without trailing characters. */
static bool parse_count(const char* text, std::size_t& result)
{
    if (*text < '0' || *text > '9') { return false; }
    char* end = nullptr;
    errno = 0;
    auto value = std::strtoull(text, &end, 10);
    if (errno == ERANGE || *end != '\0' || value == 0 || value > std::numeric_limits< std::size_t >::max())
    { return false; }
    result = static_cast< std::size_t >(value);
    return true;
}

/** The entry point selects the matched node size and live-node object-byte budget. */
int main(int argc, char** argv)
{
    if (argc != 4 || sizeof(std::size_t) != 8) { return 2; }
    std::size_t cycles;
    std::size_t size;
    std::size_t memory;
    if (!parse_count(argv[1], cycles) || !parse_count(argv[2], size)
        || !parse_count(argv[3], memory) || memory < size) { return 2; }
    if (size == 48) { bulk_balanced_tree_workload< 48 >::run(cycles, memory); return 0; }
    if (size == 64) { bulk_balanced_tree_workload< 64 >::run(cycles, memory); return 0; }
    if (size == 128) { bulk_balanced_tree_workload< 128 >::run(cycles, memory); return 0; }
    if (size == 256) { bulk_balanced_tree_workload< 256 >::run(cycles, memory); return 0; }
    return 2;
}
