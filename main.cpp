/*
 * 图书管理系统（成员 C）
 * ------------------------------------------------------------
 * 通过书号查找图书，沿叶子链表升序遍历，按父子关系打印 B+ 树。
 * LibrarySystem 维护库存及借阅信息，菜单函数负责输入和操作反馈。
 * 编译命令：g++ -std=c++11 base.cpp insert_delete.cpp main.cpp -o library.exe
 */

#include "base.h"
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <iostream>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
using namespace std;

// 从当前工作目录读取。初始书目只在没有存档时使用，永远不写回初始书目。
const char DATA_FILE[] = "data.txt";
const char TEMP_FILE[] = "data.txt.tmp";
const char INITIAL_FILE[] = "initial_books.txt";

//-------------------- B+ 树的查找与升序遍历 --------------------

Book* BPlusTree::Search(int bookID) {
    TreeNode* leaf = findLeaf(bookID);
    if (leaf == nullptr) return nullptr;

    // findPosition 也可能返回插入位置，还需要确认书号完全相等。
    int pos = findPosition(leaf, bookID);
    if (pos == leaf->keyCount || leaf->keys[pos] != bookID) return nullptr;
    return leaf->books[pos];
}

void BPlusTree::Ascend(void (*visit)(const Book&)) const {
    if (visit != nullptr) forEachBook(visit);
}

//-------------------- B+ 树的显示 --------------------

int BPlusTree::getHeight() const {
    // 所有叶子深度相同，沿最左分支向下数层即可。
    int height = 0;
    const TreeNode* node = root;
    while (node != nullptr) {
        height++;
        if (node->isLeaf) break;
        node = node->children[0];
    }
    return height;
}

void printKeys(const TreeNode* node, const char* separator) {
    for (int i = 0; i < node->keyCount; i++) {
        if (i > 0) cout << separator;
        cout << node->keys[i];
    }
}

void BPlusTree::printTree(const TreeNode* node, Vector<bool>& hasNext) const {
    // hasNext[i] 为真表示这一层还有后续兄弟，需要继续向下画竖线。
    int depth = hasNext.size_();
    for (int i = 0; i < depth - 1; i++) {
        cout << (hasNext[i] ? "│   " : "    ");
    }
    if (depth > 0) cout << (hasNext[depth - 1] ? "├── " : "└── ");

    if (node == root) cout << (node->isLeaf ? "[根节点兼叶子] " : "[根节点] ");
    else cout << (node->isLeaf ? "[叶子节点] " : "[内部节点] ");
    printKeys(node, " | ");
    cout << '\n';

    if (node->isLeaf) return;
    for (int i = 0; i <= node->keyCount; i++) {
        hasNext.push_back(i < node->keyCount);
        printTree(node->children[i], hasNext);
        hasNext.pop_back();
    }
}

void BPlusTree::printLeafChain() const {
    cout << "叶子链表\n";
    int lineWidth = 0;
    for (const TreeNode* leaf = firstLeaf; leaf != nullptr; leaf = leaf->next) {
        // 预先数出方括号、分隔符和书号位数，尽量让一个叶子完整显示在同一行。
        int width = 2 + leaf->keyCount - 1;
        for (int i = 0; i < leaf->keyCount; i++) {
            for (int id = leaf->keys[i]; id > 0; id /= 10) width++;
        }
        if (lineWidth > 0) {
            if (lineWidth + 3 + width > 72) {
                cout << " ⇄\n";
                lineWidth = 0;
            } else {
                cout << " ⇄ ";
                lineWidth += 3;
            }
        }
        cout << '[';
        printKeys(leaf, "|");
        cout << ']';
        lineWidth += width;
    }
    cout << '\n';
}

void BPlusTree::display() const {
    cout << "\n---------------- B+树结构 ----------------\n";
    cout << M << " 阶    高度 " << getHeight() << " 层    图书种类 " << bookCount << '\n';
    if (empty()) {
        cout << "[空树]\n叶子链表为空。\n";
        return;
    }
    Vector<bool> hasNext;
    printTree(root, hasNext);
    printLeafChain();
}

//-------------------- 图书管理业务 --------------------

void printBookInfo(const Book& book) {
    cout << "书号 " << book.bookID << "    书名《" << book.title
         << "》    作者 " << book.author << '\n';
}

void printBook(const Book& book) {
    printBookInfo(book);
    cout << "现存量 " << book.available << "    总库存量 " << book.total
         << "    在借记录 " << book.borrowList.size_() << '\n';
}

class LibrarySystem {
private:
    friend struct WebView;
    BPlusTree bookTree;
    // 全馆统计按册计数，只有业务成功时才更新，避免每次显示菜单都遍历全树。
    long long totalCopies;
    long long borrowedCopies;

public:
    LibrarySystem() : totalCopies(0), borrowedCopies(0) {}

    bool loadInitialData();
    bool saveToFile() const;

    const Book* findBook(int bookID) {
        return bookTree.Search(bookID);
    }

    bool addBook(int bookID, const char* title, const char* author, int quantity) {
        if (bookID <= 0 || quantity <= 0) return false;
        Book* book = bookTree.Search(bookID);
        if (book != nullptr) {
            // 补货时不修改原书名、作者和借阅链表。
            if (quantity > INT_MAX - book->total) return false;
            book->total += quantity;
            book->available += quantity;
        } else {
            if (title == nullptr || title[0] == '\0' || strlen(title) >= TITLE_LEN) return false;
            if (author == nullptr || author[0] == '\0' || strlen(author) >= AUTHOR_LEN) return false;
            book = new Book;
            book->bookID = bookID;
            strcpy(book->title, title);
            strcpy(book->author, author);
            book->total = book->available = quantity;
            if (!bookTree.Insert(book)) {
                delete book;  // 插入失败时树没有接管该对象
                return false;
            }
        }
        totalCopies += quantity;
        return true;
    }

    bool removeBook(int bookID) {
        const Book* book = findBook(bookID);
        if (book == nullptr || !book->borrowList.empty()) return false;
        // Delete 会释放 Book，注销后只能使用事先保存的库存量。
        int quantity = book->total;
        if (!bookTree.Delete(bookID)) return false;
        totalCopies -= quantity;
        return true;
    }

    bool borrowBook(int bookID, const char* readerID, const Date& dueDate) {
        Book* book = bookTree.Search(bookID);
        if (book == nullptr || book->available <= 0) return false;
        if (!book->borrowList.append(readerID, dueDate)) return false;
        book->available--;
        borrowedCopies++;
        return true;
    }

    bool returnBook(int bookID, const char* readerID) {
        Book* book = bookTree.Search(bookID);
        if (book == nullptr || !book->borrowList.remove(readerID)) return false;
        book->available++;
        borrowedCopies--;
        return true;
    }

    void listBooks() const {
        cout << "\n------------ 图书账目（书号升序）------------\n";
        if (bookTree.empty()) cout << "暂无图书。\n";
        else bookTree.Ascend(printBook);
    }

    void displayTree() const {
        bookTree.display();
    }

    void printSummary() const {
        cout << "B+树阶数 " << M << "    图书种类 " << bookTree.size_() << '\n';
        cout << "总库存 " << totalCopies << " 本    可借 " << totalCopies - borrowedCopies
             << " 本    已借出 " << borrowedCopies << " 本\n";
    }
};

//-------------------- 文件持久化 --------------------

// 文件和终端共用同一套非负整数解析规则，防止超长数字溢出。
bool parseNumber(const char* text, int& value) {
    if (text[0] == '\0') return false;
    int number = 0;
    for (int i = 0; text[i] != '\0'; i++) {
        int digit = text[i] - '0';
        if (digit < 0 || digit > 9 || number > (INT_MAX - digit) / 10) return false;
        number = number * 10 + digit;
    }
    value = number;
    return true;
}

// 文本字段中的竖线和反斜杠前加一个反斜杠，保留字段中的空格。
void writeField(FILE* file, const char* text) {
    for (int i = 0; text[i] != '\0'; i++) {
        if (text[i] == '|' || text[i] == '\\') fputc('\\', file);
        fputc(text[i], file);
    }
}

void writeBook(FILE* file, const Book& book) {
    fprintf(file, "BOOK|%d|%d|%d|", book.bookID, book.available, book.total);
    writeField(file, book.title);
    fputc('|', file);
    writeField(file, book.author);
    fputc('\n', file);
    for (const BorrowNode* p = book.borrowList.first(); p != nullptr; p = p->next) {
        fputs("LOAN|", file);
        writeField(file, p->readerID);
        const Date& d = p->dueDate;
        fprintf(file, "|%04d-%02d-%02d\n", d.year, d.month, d.day);
    }
}

bool LibrarySystem::saveToFile() const {
    // 写完并成功关闭临时文件后才替换原存档，避免写入中断时截断旧数据。
    FILE* file = fopen(TEMP_FILE, "wb");
    if (file == nullptr) return false;
    fputs("LIBRARY|1\n", file);
    bookTree.forEachBook([file](const Book& book) { writeBook(file, book); });
    fprintf(file, "END|%d\n", bookTree.size_());
    bool ok = !ferror(file);
    if (fclose(file) != 0) ok = false;
    if (ok) {
#ifdef _WIN32
        ok = MoveFileExA(TEMP_FILE, DATA_FILE, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
        ok = rename(TEMP_FILE, DATA_FILE) == 0;
#endif
    }
    if (!ok) remove(TEMP_FILE);
    return ok;
}

// 原地拆分一行，同时还原转义字符。返回字段数，格式错误时返回 0。
int splitFields(char* line, char* fields[], int capacity) {
    int count = 1;
    fields[0] = line;
    char* dest = line;
    for (char* p = line; *p != '\0'; p++) {
        if (*p == '\\') {
            p++;
            if (*p != '\\' && *p != '|') return 0;
            *dest++ = *p;
        } else if (*p == '|') {
            if (count >= capacity) return 0;
            *dest++ = '\0';
            fields[count++] = dest;
        } else {
            *dest++ = *p;
        }
    }
    *dest = '\0';
    return count;
}

// 一条 BOOK 后必须恰好有 总库存量 - 现存量 条 LOAN。
// 通过已有的入库、借阅操作重建索引和全馆统计，避免直接写入树的内部指针。
bool readCatalog(FILE* file, LibrarySystem& sys, int& lineNumber) {
    char line[2 * (TITLE_LEN + AUTHOR_LEN + READER_ID_LEN) + 64];
    int pending = 0, bookID = 0, books = 0;
    bool ended = false;
    while (true) {
        int ch = fgetc(file);
        if (ch == EOF) break;
        lineNumber++;
        int n = 0;
        while (ch != EOF && ch != '\n') {
            if (ch == 0 || n >= (int)sizeof(line) - 1) return false;
            line[n++] = (char)ch;
            ch = fgetc(file);
        }
        if (n > 0 && line[n - 1] == '\r') n--;
        line[n] = '\0';
        if (strchr(line, '\r') != nullptr) return false;
        if (lineNumber == 1) {
            const char* header = line;
            if (strncmp(header, "\xEF\xBB\xBF", 3) == 0) header += 3; // UTF-8 BOM
            if (strcmp(header, "LIBRARY|1") != 0) return false;
            continue;
        }
        if (n == 0) continue;
        if (ended) return false;

        char* fields[6];
        int count = splitFields(line, fields, 6);
        if (pending > 0) {
            Date date;
            if (count != 3 || strcmp(fields[0], "LOAN") != 0 ||
                !parseDate(fields[2], date) || !sys.borrowBook(bookID, fields[1], date)) return false;
            pending--;
        } else if (count == 6 && strcmp(fields[0], "BOOK") == 0) {
            int available, total;
            if (!parseNumber(fields[1], bookID) || !parseNumber(fields[2], available) ||
                !parseNumber(fields[3], total) || available > total) return false;
            if (sys.findBook(bookID) != nullptr ||
                !sys.addBook(bookID, fields[4], fields[5], total)) return false;
            books++;
            pending = total - available;
        } else if (count == 2 && strcmp(fields[0], "END") == 0) {
            int expected;
            if (!parseNumber(fields[1], expected) || expected != books) return false;
            ended = true;
        } else {
            return false;
        }
    }
    // 缺少结束标记可能是文件截断，不能把已读部分当作完整存档。
    if (!ended) lineNumber++;
    return ended && !ferror(file);
}

bool LibrarySystem::loadInitialData() {
    const char* path = DATA_FILE;
    FILE* file = fopen(path, "rb");
    if (file == nullptr && errno == ENOENT) {
        path = INITIAL_FILE;
        file = fopen(path, "rb");
        if (file == nullptr && errno == ENOENT) {
            cout << "未找到存档和初始书目，从空库开始。\n";
            return true;
        }
    }
    if (file == nullptr) {
        cerr << "无法打开 " << path << "，请检查文件和读取权限。\n";
        return false;
    }

    int lineNumber = 0;
    bookTree.setInsertTrace(false);
    bool ok = readCatalog(file, *this, lineNumber);
    bookTree.setInsertTrace(true);
    if (fclose(file) != 0) ok = false;
    if (!ok) {
        bookTree.clear();
        totalCopies = borrowedCopies = 0;
        cerr << path << " 第 " << lineNumber << " 行附近读取失败，请检查文件格式、库存与借阅记录。"
             << "原文件未改动。\n";
        return false;
    }
    cout << "已从 " << path << " 导入 " << bookTree.size_() << " 种图书、"
         << borrowedCopies << " 条在借记录。\n";
    return true;
}

// 两个入口共用当前目录的存档。Windows 在进程退出时自动释放独占句柄。
bool lockCatalog() {
#ifdef _WIN32
    static HANDLE lock = CreateFileA("library.lock", GENERIC_WRITE, 0, nullptr,
        OPEN_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (lock == INVALID_HANDLE_VALUE) {
        cerr << "无法独占存档，请先关闭其他终端版或网页版服务，并检查目录写入权限。\n";
        return false;
    }
#endif
    return true;
}

#ifdef LIBRARY_WEB
#include "web/bridge.h"
#else
//-------------------- 终端输入 --------------------

// 整行读取，保留书名和作者中间的空格。超长时丢弃这一行，避免影响下一项输入。
bool askText(const char* prompt, char* text, int capacity) {
    while (true) {
        cout << prompt;
        if (!cin.getline(text, capacity)) {
            if (cin.eof() || cin.bad()) return false;
            cin.clear();
            cin.ignore(INT_MAX, '\n');
            cout << "输入过长，最多允许 " << capacity - 1 << " 个字节，请重新输入。\n";
            continue;
        }
        int begin = 0;
        int end = (int)strlen(text);
        while (begin < end && (text[begin] == ' ' || text[begin] == '\t')) begin++;
        while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t'
                              || text[end - 1] == '\r')) end--;
        if (begin == end) {
            cout << "输入不能为空，请重新输入。\n";
            continue;
        }
        memmove(text, text + begin, end - begin);
        text[end - begin] = '\0';
        if (strchr(text, '\r') != nullptr) {
            cout << "输入中不能包含回车符，请重新输入。\n";
            continue;
        }
        return true;
    }
}

// 菜单可以选择 0，书号和入库数量必须是正整数。
bool askInt(const char* prompt, int& value, int minimum = 1, int maximum = INT_MAX) {
    char text[64];
    while (askText(prompt, text, sizeof(text))) {
        int number;
        if (parseNumber(text, number) && number >= minimum && number <= maximum) {
            value = number;
            return true;
        }
        cout << "请输入 " << minimum << " 到 " << maximum << " 之间的整数。\n";
    }
    return false;
}

bool askDate(Date& date) {
    char text[32];
    while (askText("请输入约定归还日期（YYYY-MM-DD）：", text, sizeof(text))) {
        if (parseDate(text, date)) return true;
        cout << "日期格式错误，请按 YYYY-MM-DD 输入。\n";
    }
    return false;
}

//-------------------- 四项业务的操作反馈 --------------------

// 只保存操作前后的数量，避免复制 Book 内的借阅链表。
struct Stock {
    int available;
    int total;
    int borrowed;

    explicit Stock(const Book* book) : available(0), total(0), borrowed(0) {
        if (book != nullptr) {
            available = book->available;
            total = book->total;
            borrowed = book->borrowList.size_();
        }
    }
};

void printChange(const Stock& before, const Book* book) {
    Stock after(book);
    cout << "现存量 " << before.available << " → " << after.available
         << "    总库存量 " << before.total << " → " << after.total
         << "    在借记录 " << before.borrowed << " → " << after.borrowed << '\n';
}

bool menuAddBook(LibrarySystem& sys) {
    int bookID, quantity;
    if (!askInt("请输入书号：", bookID)) return false;
    const Book* book = sys.findBook(bookID);
    Stock before(book);
    char title[TITLE_LEN] = {};
    char author[AUTHOR_LEN] = {};
    if (book == nullptr) {
        cout << "登记新书\n";
        if (!askText("请输入书名：", title, TITLE_LEN)) return false;
        if (!askText("请输入作者：", author, AUTHOR_LEN)) return false;
    } else {
        cout << "该书已登记，补充库存。\n";
        printBook(*book);
    }
    if (!askInt("请输入新增数量：", quantity)) return false;
    if (!sys.addBook(bookID, title, author, quantity)) {
        cout << "入库失败，请检查图书信息及库存量是否超出上限。\n";
        return false;
    }
    cout << (book == nullptr ? "新书入库成功！\n" : "补充库存成功！\n");
    book = sys.findBook(bookID);
    printBookInfo(*book);
    printChange(before, book);
    return true;
}

bool menuRemoveBook(LibrarySystem& sys) {
    int bookID;
    if (!askInt("请输入要注销的书号：", bookID)) return false;
    const Book* book = sys.findBook(bookID);
    if (book == nullptr) {
        cout << "注销失败，未找到该书。\n";
        return false;
    }
    printBook(*book);
    if (!book->borrowList.empty()) {
        cout << "注销失败，仍有 " << book->borrowList.size_() << " 本尚未归还。\n";
        return false;
    }
    Stock before(book);
    if (!sys.removeBook(bookID)) {
        cout << "注销失败。\n";
        return false;
    }
    cout << "注销成功！已清除书号 " << bookID << " 的全部库存。\n";
    printChange(before, nullptr);
    return true;
}

bool menuBorrowBook(LibrarySystem& sys) {
    int bookID;
    if (!askInt("请输入要借阅的书号：", bookID)) return false;
    const Book* book = sys.findBook(bookID);
    if (book == nullptr) {
        cout << "借阅失败，未找到该书。\n";
        return false;
    }
    printBook(*book);
    if (book->available == 0) {
        cout << "借阅失败，该书已全部借出。\n";
        return false;
    }
    char readerID[READER_ID_LEN];
    if (!askText("请输入借阅人书证号：", readerID, READER_ID_LEN)) return false;
    if (book->borrowList.find(readerID) != nullptr) {
        cout << "借阅失败，该读者已借阅此书，请归还后再借。\n";
        return false;
    }
    Date dueDate;
    if (!askDate(dueDate)) return false;
    Stock before(book);
    if (!sys.borrowBook(bookID, readerID, dueDate)) {
        cout << "借阅登记失败。\n";
        return false;
    }
    cout << "借阅成功！\n";
    printBookInfo(*book);
    cout << "借阅人 " << readerID << "    约定归还日期 ";
    printDate(dueDate);
    cout << '\n';
    printChange(before, book);
    return true;
}

bool menuReturnBook(LibrarySystem& sys) {
    int bookID;
    char readerID[READER_ID_LEN];
    if (!askInt("请输入要归还的书号：", bookID)) return false;
    if (!askText("请输入归还人书证号：", readerID, READER_ID_LEN)) return false;
    const Book* book = sys.findBook(bookID);
    if (book == nullptr) {
        cout << "归还失败，未找到该书。\n";
        return false;
    }
    Stock before(book);
    if (!sys.returnBook(bookID, readerID)) {
        cout << "归还失败，未找到该读者对这本书的借阅记录。\n";
        return false;
    }
    cout << "归还成功！\n";
    printBookInfo(*book);
    cout << "归还人 " << readerID << '\n';
    printChange(before, book);
    return true;
}

void menuSearchBook(LibrarySystem& sys) {
    int bookID;
    if (!askInt("请输入要查询的书号：", bookID)) return;
    const Book* book = sys.findBook(bookID);
    if (book == nullptr) {
        cout << "未找到该书。\n";
        return;
    }
    printBook(*book);
    book->borrowList.print();
}

//-------------------- 主菜单 --------------------

void printMenu(const LibrarySystem& sys) {
    cout << "\n================ B+树图书管理系统 ================\n";
    sys.printSummary();
    cout << "--------------------------------------------------\n";
    cout << "  1. 采编入库          2. 清除库存\n";
    cout << "  3. 图书借阅          4. 图书归还\n";
    cout << "  5. 按书号查询图书    6. 查看全部图书\n";
    cout << "  7. 显示B+树结构      0. 退出系统\n";
    cout << "--------------------------------------------------\n";
}

int main() {
#ifdef _WIN32
    // Windows 终端使用 UTF-8 显示中文和树形连接线，退出时恢复原代码页。
    UINT inputCP = GetConsoleCP();
    UINT outputCP = GetConsoleOutputCP();
    if (inputCP) SetConsoleCP(CP_UTF8);
    if (outputCP) SetConsoleOutputCP(CP_UTF8);
#endif
    LibrarySystem sys;
    bool loaded = lockCatalog() && sys.loadInitialData();
    bool unsaved = false;
    if (loaded) cout << "入库、注销、借阅和归还成功后自动保存到 " << DATA_FILE << "。\n";
    while (loaded && cin.good()) {
        printMenu(sys);
        if (unsaved) cout << "当前有未保存的改动，请检查目录写入权限，下次修改或退出时会重试。\n";
        int choice;
        if (!askInt("请选择功能（0-7）：", choice, 0, 7) || choice == 0) {
            if (unsaved) {
                unsaved = !sys.saveToFile();
                if (unsaved && cin.good()) {
                    cout << "保存仍然失败，强制退出将丢失未保存的改动。\n";
                    int discard;
                    if (askInt("0 返回菜单，1 放弃未保存的改动并退出：", discard, 0, 1)
                        && discard == 0) continue;
                }
            }
            break;
        }

        bool success = true;
        switch (choice) {
            case 1: success = menuAddBook(sys); break;
            case 2: success = menuRemoveBook(sys); break;
            case 3: success = menuBorrowBook(sys); break;
            case 4: success = menuReturnBook(sys); break;
            case 5: menuSearchBook(sys); break;
            case 6: sys.listBooks(); break;
            case 7: sys.displayTree(); break;
        }

        // 四项业务均显示当前树，即使本次操作失败或只改变了库存。
        if (choice >= 1 && choice <= 4) {
            if (success) {
                unsaved = !sys.saveToFile();
                if (unsaved) cerr << "自动保存失败，本次修改仅保留在内存中，原存档未改动。\n";
            } else {
                cout << "本次操作未改变数据。\n";
            }
            sys.displayTree();
        }
    }
    if (unsaved) cerr << "退出时仍有改动未能保存。\n";
    cout << "退出系统。\n" << flush;
#ifdef _WIN32
    if (inputCP) SetConsoleCP(inputCP);
    if (outputCP) SetConsoleOutputCP(outputCP);
#endif
    return loaded && !unsaved ? 0 : 1;
}
#endif  // LIBRARY_WEB
