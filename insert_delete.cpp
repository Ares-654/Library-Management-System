/*
 * 图书管理系统（成员 B）
 * ------------------------------------------------------------
 * 插入时先写入叶子，发生上溢后逐层分裂。
 * 删除时优先向同一父节点下的兄弟借位，借不到再合并。
 * 叶子存放图书，内部节点的每个分隔键都等于其右侧子树的最小书号。
 */

#include "base.h"
#include <iostream>
using namespace std;

//-------------------- 插入与分裂 --------------------

bool BPlusTree::Insert(Book* book) {
    if (book == nullptr || book->bookID <= 0) return false;

    if (root == nullptr) {
        root = createNode(true);
        linkLeafAfter(nullptr, root);
        if (SHOW_PROCESS) cout << "[B+树] 创建根节点，当前根节点也是第一个叶子。\n";
    }

    TreeNode* leaf = findLeaf(book->bookID);
    int pos = findPosition(leaf, book->bookID);
    if (pos < leaf->keyCount && leaf->keys[pos] == book->bookID) {
        return false;    // 书号已存在，传入的图书仍由调用方处理
    }

    insertLeafEntry(leaf, pos, book);
    bookCount++;
    if (SHOW_PROCESS) cout << "[B+树] 插入书号 " << book->bookID << "。\n";

    if (leaf->keyCount > MAX_KEYS) splitLeaf(leaf);
    return true;
}

void BPlusTree::splitLeaf(TreeNode* leaf) {
    TreeNode* right = createNode(true);
    int leftCount = (leaf->keyCount + 1) / 2;

    // 例如 5 阶树上溢后有 5 条记录，左边保留 3 条，右边移入 2 条。
    // 按原顺序追加到新叶子，图书对象及其借阅链表都留在原来的地址。
    for (int i = leftCount; i < leaf->keyCount; i++) {
        insertLeafEntry(right, right->keyCount, leaf->books[i]);
        leaf->books[i] = nullptr;
        leaf->keys[i] = 0;
    }
    leaf->keyCount = leftCount;
    linkLeafAfter(leaf, right);

    // 分隔键复制到父节点，右叶子中仍然保留这条记录。
    if (SHOW_PROCESS) {
        cout << "[B+树] 叶子节点上溢，分裂后将右叶最小书号 "
             << right->keys[0] << " 复制到父节点。\n";
    }
    insertIntoParent(leaf, right->keys[0], right);
}

void BPlusTree::splitInternal(TreeNode* node) {
    int mid = node->keyCount / 2;
    int key = node->keys[mid];
    TreeNode* right = createNode(false);

    // 中间分隔键上移，它右侧的第一个孩子成为新节点的 children[0]。
    right->children[0] = node->children[mid + 1];
    right->children[0]->parent = right;
    node->children[mid + 1] = nullptr;
    node->keys[mid] = 0;

    for (int i = mid + 1; i < node->keyCount; i++) {
        insertInternalEntry(right, right->keyCount, node->keys[i], node->children[i + 1]);
        node->keys[i] = 0;
        node->children[i + 1] = nullptr;
    }
    node->keyCount = mid;

    if (SHOW_PROCESS) {
        cout << "[B+树] 内部节点上溢，分裂并提升分隔键 " << key << "。\n";
    }
    insertIntoParent(node, key, right);
}

void BPlusTree::insertIntoParent(TreeNode* left, int key, TreeNode* right) {
    TreeNode* parent = left->parent;
    if (parent == nullptr) {
        // 原根分裂，创建一个只有两个孩子的新根。
        root = createNode(false);
        root->children[0] = left;
        left->parent = root;
        insertInternalEntry(root, 0, key, right);
        if (SHOW_PROCESS) cout << "[B+树] 原根分裂，树高增加一层。\n";
        return;
    }

    int pos = findChildIndex(parent, left);
    insertInternalEntry(parent, pos, key, right);
    if (parent->keyCount > MAX_KEYS) splitInternal(parent);
}

//-------------------- 删除与分隔键更新 --------------------

bool BPlusTree::Delete(int bookID) {
    TreeNode* leaf = findLeaf(bookID);
    if (leaf == nullptr) return false;
    int pos = findPosition(leaf, bookID);
    if (pos == leaf->keyCount || leaf->keys[pos] != bookID) return false;

    // 业务层在调用 Delete 前已检查借阅记录。只有注销时才释放图书对象。
    Book* book = removeLeafEntry(leaf, pos);
    delete book;
    bookCount--;
    if (SHOW_PROCESS) cout << "[B+树] 删除书号 " << bookID << "。\n";

    if (leaf == root) {
        adjustRoot();
    } else if (leaf->keyCount < MIN_LEAF_KEYS) {
        // 下溢的叶子可能已经为空，等借位或合并完成后再更新分隔键。
        fixUnderflow(leaf);
    } else if (pos == 0) {
        // 即使没有下溢，原来的最小书号也已经失效。
        updateParentKey(leaf);
    }
    return true;
}

// 在借位和最小书号变化时，统一记录分隔键的变化。
static void setSeparator(TreeNode* parent, int pos, int key) {
    if (parent->keys[pos] == key) return;
    if (SHOW_PROCESS) {
        cout << "[B+树] 更新分隔键 " << parent->keys[pos] << " -> " << key << "。\n";
    }
    parent->keys[pos] = key;
}

void BPlusTree::updateParentKey(TreeNode* node) {
    TreeNode* leaf = node;
    while (!leaf->isLeaf) leaf = leaf->children[0];
    int minKey = leaf->keys[0];

    // 第 0 个孩子的最小书号也是父节点整棵子树的最小书号。
    // 沿最左分支向上，直到找到真正存放这个分隔键的祖先。
    while (node->parent != nullptr) {
        TreeNode* parent = node->parent;
        int pos = findChildIndex(parent, node);
        if (pos > 0) {
            setSeparator(parent, pos - 1, minKey);
            return;
        }
        node = parent;
    }
}

//-------------------- 下溢处理 --------------------

void BPlusTree::fixUnderflow(TreeNode* node) {
    if (node == root) {
        adjustRoot();
        return;
    }
    int minKeys = node->isLeaf ? MIN_LEAF_KEYS : MIN_INTERNAL_KEYS;
    if (node->keyCount >= minKeys) return;

    TreeNode* parent = node->parent;
    int pos = findChildIndex(parent, node);
    // 叶子链表可能跨越不同父节点，所以从父节点的孩子数组中找兄弟。
    TreeNode* left = pos > 0 ? parent->children[pos - 1] : nullptr;
    TreeNode* right = pos < parent->keyCount ? parent->children[pos + 1] : nullptr;

    if (left != nullptr && left->keyCount > minKeys) {
        borrowFromLeft(node, left);
        return;
    }
    if (right != nullptr && right->keyCount > minKeys) {
        borrowFromRight(node, right);
        return;
    }

    // 两边都无法借位时，优先并入左兄弟。没有左兄弟就保留当前节点。
    int sep = left != nullptr ? pos - 1 : pos;
    TreeNode* keep = parent->children[sep];
    TreeNode* drop = parent->children[sep + 1];
    if (node->isLeaf) mergeLeaf(keep, drop);
    else mergeInternal(keep, drop);

    // 合并后右节点的记录或孩子已全部转移，只释放这个节点本身。
    removeInternalEntry(parent, sep);
    delete drop;
    if (keep->isLeaf && left == nullptr) updateParentKey(keep);

    // 父节点少了一个分隔键，可能继续下溢。
    fixUnderflow(parent);
}

void BPlusTree::borrowFromLeft(TreeNode* node, TreeNode* left) {
    if (node->isLeaf) {
        if (SHOW_PROCESS) cout << "[B+树] 叶子节点下溢，向左兄弟借一条记录。\n";
        Book* book = removeLeafEntry(left, left->keyCount - 1);
        insertLeafEntry(node, 0, book);
        updateParentKey(node);
        return;
    }

    // 左兄弟的最后一个孩子移到本节点最左侧，原父分隔键随之下移。
    if (SHOW_PROCESS) cout << "[B+树] 内部节点下溢，向左兄弟借一个孩子。\n";
    TreeNode* parent = node->parent;
    int sep = findChildIndex(parent, node) - 1;
    int last = left->keyCount - 1;
    int newKey = left->keys[last];
    TreeNode* child = removeInternalEntry(left, last);
    insertInternalEntry(node, 0, parent->keys[sep], child, false);
    setSeparator(parent, sep, newKey);
}

void BPlusTree::borrowFromRight(TreeNode* node, TreeNode* right) {
    if (node->isLeaf) {
        if (SHOW_PROCESS) cout << "[B+树] 叶子节点下溢，向右兄弟借一条记录。\n";
        Book* book = removeLeafEntry(right, 0);
        insertLeafEntry(node, node->keyCount, book);
        // 当前叶子可能刚删掉了最小值，右兄弟也失去了第一条记录。
        updateParentKey(node);
        updateParentKey(right);
        return;
    }

    // 右兄弟的第一个孩子移到本节点末尾，它原来的第一个分隔键补到父节点。
    if (SHOW_PROCESS) cout << "[B+树] 内部节点下溢，向右兄弟借一个孩子。\n";
    TreeNode* parent = node->parent;
    int sep = findChildIndex(parent, node);
    int newKey = right->keys[0];
    TreeNode* child = removeInternalEntry(right, 0, false);
    insertInternalEntry(node, node->keyCount, parent->keys[sep], child);
    setSeparator(parent, sep, newKey);
}

//-------------------- 兄弟合并与根节点调整 --------------------

void BPlusTree::mergeLeaf(TreeNode* left, TreeNode* right) {
    if (SHOW_PROCESS) cout << "[B+树] 叶子节点下溢，合并相邻叶子。\n";
    for (int i = 0; i < right->keyCount; i++) {
        insertLeafEntry(left, left->keyCount, right->books[i]);
    }
    unlinkLeaf(right);
}

void BPlusTree::mergeInternal(TreeNode* left, TreeNode* right) {
    // 右节点的第 0 个孩子在原节点中没有对应的键，需要带下父节点的分隔键。
    TreeNode* parent = left->parent;
    int sep = findChildIndex(parent, left);
    if (SHOW_PROCESS) {
        cout << "[B+树] 内部节点下溢，合并兄弟并下移分隔键 "
             << parent->keys[sep] << "。\n";
    }
    insertInternalEntry(left, left->keyCount, parent->keys[sep], right->children[0]);
    for (int i = 0; i < right->keyCount; i++) {
        insertInternalEntry(left, left->keyCount, right->keys[i], right->children[i + 1]);
    }
}

void BPlusTree::adjustRoot() {
    if (root == nullptr || root->keyCount > 0) return;

    TreeNode* oldRoot = root;
    if (oldRoot->isLeaf) {
        unlinkLeaf(oldRoot);
        root = nullptr;
        if (SHOW_PROCESS) cout << "[B+树] 最后一种图书已删除，恢复为空树。\n";
    } else {
        root = oldRoot->children[0];
        root->parent = nullptr;
        if (SHOW_PROCESS) cout << "[B+树] 唯一的孩子接替原根，树高降低一层。\n";
    }
    delete oldRoot;
}
