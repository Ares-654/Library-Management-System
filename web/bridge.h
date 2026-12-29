// 用 -DLIBRARY_WEB 编译 main.cpp 时启用此入口。
// 一次启动只构造一棵树。按行接收命令，输出算法提示及一行 @ 开头的 JSON。
#ifndef LIBRARY_WEB_BRIDGE_H
#define LIBRARY_WEB_BRIDGE_H

void jsonText(const char* value) {
    cout << '"';
    for (const unsigned char* p = (const unsigned char*)value; *p; p++) {
        if (*p < 32) {
            char escape[7];
            snprintf(escape, sizeof(escape), "\\u%04x", (unsigned int)*p);
            cout << escape;
        } else {
            if (*p == '"' || *p == '\\') cout << '\\';
            cout << *p;
        }
    }
    cout << '"';
}

struct WebView {
    static void node(const TreeNode* n) {
        if (!n) {
            cout << "null";
            return;
        }
        cout << "{\"keys\":[";
        for (int i = 0; i < n->keyCount; i++) {
            if (i) cout << ',';
            cout << n->keys[i];
        }
        cout << ']';
        if (!n->isLeaf) {
            cout << ",\"children\":[";
            for (int i = 0; i <= n->keyCount; i++) {
                if (i) cout << ',';
                node(n->children[i]);
            }
            cout << ']';
        } else if (n->next && n->next->prev == n) {
            cout << ",\"next\":" << n->next->keys[0];
        }
        cout << '}';
    }

    static void snapshot(const LibrarySystem& sys, const char* error, bool saved) {
        cout << "@{\"error\":";
        jsonText(error);
        cout << ",\"saved\":" << (saved ? "true" : "false")
             << ",\"order\":" << M << ",\"height\":" << sys.bookTree.getHeight()
             << ",\"total\":" << sys.totalCopies << ",\"borrowed\":" << sys.borrowedCopies
             << ",\"root\":";
        node(sys.bookTree.root);
        cout << ",\"books\":[";
        bool first = true;
        sys.bookTree.forEachBook([&first](const Book& b) {
            if (!first) cout << ',';
            first = false;
            cout << "{\"id\":" << b.bookID << ",\"title\":";
            jsonText(b.title);
            cout << ",\"author\":";
            jsonText(b.author);
            cout << ",\"total\":" << b.total << ",\"available\":" << b.available << ",\"loans\":[";
            for (const BorrowNode* p = b.borrowList.first(); p; p = p->next) {
                if (p != b.borrowList.first()) cout << ',';
                cout << "{\"reader\":";
                jsonText(p->readerID);
                cout << ",\"due\":\"";
                printDate(p->dueDate);
                cout << "\"}";
            }
            cout << "]}";
        });
        cout << "]}\n" << flush;
    }
};

// 复用存档中的分隔符转义、数字解析以及终端的四个业务函数。
const char* execute(LibrarySystem& sys, char* line, bool& saved) {
    char* fields[7];
    int count = splitFields(line, fields, 7);
    if (count != 7) return "命令格式不正确。";
    const char* op = fields[0];
    if (!strcmp(op, "save")) {
        saved = sys.saveToFile();
        return "";
    }
    int id;
    if (!parseNumber(fields[1], id) || id <= 0) return "请输入有效的正整数书号。";
    const Book* book = sys.findBook(id);
    if (!book && strcmp(op, "add")) return "未找到该书号。";
    if (!strcmp(op, "search")) return "";
    if (!strcmp(op, "add")) {
        int quantity;
        if (!parseNumber(fields[4], quantity) || quantity <= 0) return "新增数量必须为正整数。";
        if (!sys.addBook(id, fields[2], fields[3], quantity)) return "请检查书名、作者长度和库存上限。";
    } else if (!strcmp(op, "remove")) {
        if (!sys.removeBook(id)) return "这本书还有在借副本，请全部归还后再注销。";
    } else if (!strcmp(op, "borrow")) {
        Date due;
        if (book->available == 0) return "该书已全部借出。";
        if (book->borrowList.find(fields[5])) return "该读者已借阅此书，请归还后再借。";
        if (!parseDate(fields[6], due)) return "请按 YYYY-MM-DD 输入约定归还日期。";
        if (!sys.borrowBook(id, fields[5], due)) return "请检查书证号，长度应为 1 到 31 字节。";
    } else if (!strcmp(op, "return")) {
        if (!sys.returnBook(id, fields[5])) return "没有找到该书证号对应的借阅记录。";
    } else return "无法识别操作。";
    saved = sys.saveToFile();
    return "";
}

int main() {
    LibrarySystem sys;
    if (!lockCatalog() || !sys.loadInitialData()) return 1;
    bool saved = true;
    WebView::snapshot(sys, "", saved);
    char line[2048];
    while (cin.getline(line, sizeof(line))) {
        const char* error = execute(sys, line, saved);
        WebView::snapshot(sys, error, saved);
    }
    if (!saved && !sys.saveToFile()) {
        cerr << "退出时仍有未保存的改动。\n";
        return 1;
    }
    return 0;
}

#endif
