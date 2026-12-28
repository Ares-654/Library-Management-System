/*
 * 全国交通咨询模拟（精简终端版）
 * ------------------------------------------------------------
 * 只完成题目描述与实现提示中的基本要求：
 *   1. 用邻接表存城市之间的火车、飞机班次；
 *   2. 可添加/删除城市，添加/删除列车时刻和航班；
 *   3. 可按“最快到达、最省钱、最少中转”三种原则咨询；
 *   4. 候车时间计入全程耗时，全程只坐火车或只坐飞机；
 *   5. 键盘输入和文本文件输入两种方式，纯终端菜单操作。
 *
 * 不使用 STL：Vector<T> 是自己写的动态数组，邻接表是
 * Vector<Vector<int>>，Dijkstra 用两层循环直接找最小值，不借助
 * vector、map、string、queue、priority_queue、algorithm 等 STL 内容。
 *
 * 记号约定：
 *   - 每条时刻表记录是一段可以乘坐的班次，例如“G101 北京->郑州”；
 *   - 中转次数 = 乘坐的班次数 - 1；
 *   - 班次每天循环，时间都用 00:00 起的分钟数存储，跨日自然由
 *     “到达分钟数 >= 1440” 表示。
 */

#include <iostream>
#include <fstream>
#include <cstring>
#include <cstdio>
using namespace std;

const int NAME_LEN = 32;      // 城市名最大长度（含结尾的 '\0'）
const int NO_LEN = 20;        // 车次号/航班号最大长度
const int INF = 1000000000;   // 表示“还不可达”的无穷大

const int FASTEST = 1;        // 最快到达
const int CHEAPEST = 2;       // 最省钱
const int FEWEST = 3;         // 最少中转

struct City {
    char name[NAME_LEN];
};

struct Edge {
    int from;                 // 起点城市编号（从 0 开始）
    int to;                   // 终点城市编号
    char no[NO_LEN];          // 车次号或航班号，例如 G101、CA1001
    int depart;               // 发车时刻：00:00 起的分钟数，0~1439
    int duration;             // 历时：分钟数
    int price;                // 票价：元
    bool valid;               // false 表示这条记录已被删除
};

//手搓动态数组，包括push_back、pop_back、resize、clear、按下标访问、拷贝构造和赋值功能

template <typename T>
class Vector {
private:
    T* data;
    int count;
    int capacity;

    void reallocate(int newCapacity) {
        T* newData = new T[newCapacity];
        for (int i = 0; i < count; i++) {
            newData[i] = data[i];
        }
        delete[] data;
        data = newData;
        capacity = newCapacity;    
    }

public:
    Vector() : data(nullptr), count(0), capacity(0) {}

    explicit Vector(int n) : data(nullptr), count(0), capacity(0) {
        if (n > 0) {
            data = new T[n]();
            count = n;
            capacity = n;
        }
    }

    Vector(const Vector<T>& other)
        : data(nullptr), count(other.count), capacity(other.capacity) {
        data = new T[capacity > 0 ? capacity : 1];
        for (int i = 0; i < count; i++) {
            data[i] = other.data[i];
        }
    }

    Vector<T>& operator=(const Vector<T>& other) {
        if (this == &other) return *this;
        T* newData = new T[other.capacity > 0 ? other.capacity : 1];
        for (int i = 0; i < other.count; i++) {
            newData[i] = other.data[i];
        }
        delete[] data;
        data = newData;
        count = other.count;
        capacity = other.capacity;
        return *this;
    }

    ~Vector() {
        delete[] data;
    }

    void push_back(const T& value) {
        if (count == capacity) {
            reallocate(capacity == 0 ? 4 : capacity * 2);
        }
        data[count] = value;
        count++;
    }

    void pop_back() {
        if (count > 0) count--;
    }

    void clear() {
        count = 0;
    }

    void resize(int n) {
        if (n > capacity) {
            int newCapacity = capacity == 0 ? 4 : capacity;
            while (newCapacity < n) newCapacity *= 2;
            reallocate(newCapacity);
        }
        // 新增出来的位置要赋默认值，避免留下旧数据
        for (int i = count; i < n; i++) {
            data[i] = T();
        }
        count = n;
    }

    int size_() const {
        return count;
    }

    T& operator[](int index) {
        return data[index];
    }

    const T& operator[](int index) const {
        return data[index];
    }
};

//把 "HH:MM" 解析成分钟数；格式不对返回 false
bool parseTime(const char* text, int& minutes) {
    int h = 0, m = 0;
    if (sscanf(text, "%d:%d", &h, &m) != 2) return false;
    if (h < 0 || h > 23 || m < 0 || m > 59) return false;
    minutes = h * 60 + m;
    return true;
}

//把分钟数写成"HH:MM"；out至少要有 6 个字符
void makeTime(int minute, char out[6]) {
    minute %= 1440;
    if (minute < 0) minute += 1440;
    int h = minute / 60;
    int m = minute % 60;
    out[0] = (char)('0' + h / 10);
    out[1] = (char)('0' + h % 10);
    out[2] = ':';
    out[3] = (char)('0' + m / 10);
    out[4] = (char)('0' + m % 10);
    out[5] = '\0';
}

const char* modeName(int mode) {
    return mode == 1 ? "火车" : "飞机";
}

const char* criterionName(int criterion) {
    if (criterion == FASTEST) return "最快到达";
    if (criterion == CHEAPEST) return "最省钱";
    return "最少中转";
}

//在时刻arrive到达某站后，下一班钟点为depart的车最早什么时候发车
int nextDeparture(int arrive, int depart) {
    int dayStart = (arrive / 1440) * 1440;
    int result = dayStart + depart;
    if (result < arrive) result += 1440;   // 今天这班已经错过，等明天
    return result;
}

/*
 * 三种目标都按“当前最优标签”比较：
 *   最快：     到达时刻越小越好
 *   最省钱：   花费越小越好；花费相同时选更早到达
 *   最少中转： 乘车次数越少越好（中转次数 = 乘车次数 - 1）；
 *              乘车次数相同时选更早到达
 * 注意：对于最省钱和最少中转，若有一个更贵的标签虽然到得更早，它也不能让后面的行程更便宜或换乘更少，因为我们可以一直等到同一班车；所以每个城市保留一个最优标签就够了。
 */
bool betterLabel(int criterion, int arrive, int cost, int rides,
                 int oldArrive, int oldCost, int oldRides) {
    if (criterion == FASTEST) {
        return arrive < oldArrive;
    }
    if (criterion == CHEAPEST) {
        if (cost != oldCost) return cost < oldCost;
        return arrive < oldArrive;
    }
    // FEWEST
    if (rides != oldRides) return rides < oldRides;
    return arrive < oldArrive;
}

struct PlanResult {//这个是一会记录shortestPath()返回结果的容器：一次路线规划的结果全部装在这个结构体里面返回给调用方
    bool found;             // true记录有没有找到路线，后面构造函数里面默认是false
    int arrive;             // 到达终点的绝对分钟数，可能已经跨日
    int cost;               // 总票价
    int rides;              // 乘坐的班次数,中转次数等于班次数-1
    Vector<int> edgeIds;    // 依次乘坐的边编号
    PlanResult():found(false),arrive(0),cost(0),rides(0){}//默认构造函数
};


//表示交通方式的图，火车和飞机各自创建一个RouteGraph，从而避免两种交通工具混在一起
class RouteGraph {
public:
    Vector<Edge> edges;//第一个vector保存所有的边
    Vector<Vector<int>> adj;//邻接表：第二个vector是一个二维数组，保存从城市u出发的所有边在edges中的下标
    int cityCount;

    RouteGraph() : cityCount(0) {}

    void clear() {
        edges.clear();
        adj.clear();
        cityCount = 0;
    }

    // 城市数量可能变化，每次变化后按当前城市数重新挂一遍邻接表
    void rebuildAdj(int n) {
        cityCount = n;
        adj.resize(n);
        for (int i = 0; i < n; i++) {
            adj[i].clear();
        }
        for (int i = 0; i < edges.size_(); i++) {
            if (edges[i].valid) {
                adj[edges[i].from].push_back(i);
            }
        }
    }

    bool hasNo(const char* no) const {
        for (int i = 0; i < edges.size_(); i++) {
            if (edges[i].valid && strcmp(edges[i].no, no) == 0) {
                return true;
            }
        }
        return false;
    }

    // 只把边标成无效，不删除数组元素，避免邻接表里的下标全部要改
    bool removeByNo(const char* no) {
        for (int i = 0; i < edges.size_(); i++) {
            if (edges[i].valid && strcmp(edges[i].no, no) == 0) {
                edges[i].valid = false;
                return true;
            }
        }
        return false;
    }

    /*
     * Dijkstra 算法。
     * startTime 是出发时刻（0~1439 的分钟数），criterion 是三种目标之一。
     * 返回找到的最优方案；找不到时 found=false。
     */
    PlanResult shortestPath(int start, int target, int startTime,
                            int criterion) const {
        int n = cityCount;

        // bestArrive[i]：当前找到的到城市 i 的最优标签的三个分量
        Vector<int> bestArrive(n);
        Vector<int> bestCost(n);
        Vector<int> bestRides(n);
        Vector<int> prevNode(n);    // 用于回溯路径：i 是从哪个城市来的
        Vector<int> prevEdge(n);    // 用于回溯路径：乘的是哪一条边
        Vector<char> done(n);

        for (int i = 0; i < n; i++) {
            bestArrive[i] = INF;
            bestCost[i] = INF;
            bestRides[i] = INF;
            prevNode[i] = -1;
            prevEdge[i] = -1;
            done[i] = 0;
        }

        // 起点：已经在起点，出发时刻为 startTime，花费 0，还没坐车
        bestArrive[start] = startTime;
        bestCost[start] = 0;
        bestRides[start] = 0;

        // 没有堆，每轮从尚未确定的城市里线性找当前最优的，n 很小，最好懂
        for (int round = 0; round < n; round++) {
            int u = -1;
            for (int i = 0; i < n; i++) {
                if (done[i] || bestArrive[i] == INF) continue;
                if (u == -1 ||
                    betterLabel(criterion, bestArrive[i], bestCost[i], bestRides[i],
                                bestArrive[u], bestCost[u], bestRides[u])) {
                    u = i;
                }
            }
            if (u == -1) break;       // 剩下的城市都不可达
            done[u] = 1;               // u 的标签已经确定
            if (u == target) break;    // 终点最优值确定，可以结束

            // 枚举从 u 出发的每一条有效边
            for (int k = 0; k < adj[u].size_(); k++) {
                int edgeId = adj[u][k];
                const Edge& e = edges[edgeId];
                if (!e.valid) continue;

                int departAbs = nextDeparture(bestArrive[u], e.depart);
                int arriveAbs = departAbs + e.duration;
                int newCost = bestCost[u] + e.price;
                int newRides = bestRides[u] + 1;
                int v = e.to;

                if (betterLabel(criterion, arriveAbs, newCost, newRides,
                                bestArrive[v], bestCost[v], bestRides[v])) {
                    bestArrive[v] = arriveAbs;
                    bestCost[v] = newCost;
                    bestRides[v] = newRides;
                    prevNode[v] = u;
                    prevEdge[v] = edgeId;
                }
            }
        }

        PlanResult result;
        if (bestArrive[target] == INF) {
            return result;             // 找不到路线
        }
        result.found = true;
        result.arrive = bestArrive[target];
        result.cost = bestCost[target];
        result.rides = bestRides[target];

        // 从终点沿 prevNode / prevEdge 回溯到起点，再把边序反过来
        Vector<int> reversedEdges;
        int cur = target;
        while (cur != start) {
            reversedEdges.push_back(prevEdge[cur]);
            cur = prevNode[cur];
        }
        for (int i = reversedEdges.size_() - 1; i >= 0; i--) {
            result.edgeIds.push_back(reversedEdges[i]);
        }
        return result;
    }
};

class TransportSystem {
public:
    Vector<City> cities;
    RouteGraph trainGraph;
    RouteGraph planeGraph;
    char dataFile[260];     // 当前数据文件路径

    TransportSystem() {
        strcpy(dataFile, "data.txt");
    }

    void clearAll() {
        cities.clear();
        trainGraph.clear();
        planeGraph.clear();
    }

    int findCity(const char* name) const {
        for (int i = 0; i < cities.size_(); i++) {
            if (strcmp(cities[i].name, name) == 0) return i;
        }
        return -1;
    }

    bool addCity(const char* name) {
        if (findCity(name) >= 0) return false;          // 城市已存在
        if (strlen(name) >= NAME_LEN) return false;    // 名字太长
        City c;
        strcpy(c.name, name);
        cities.push_back(c);
        // 城市数加一，两个图的邻接表都调整一下
        trainGraph.rebuildAdj(cities.size_());
        planeGraph.rebuildAdj(cities.size_());
        return true;
    }

    bool removeCity(const char* name) {
        int index = findCity(name);
        if (index < 0) return false;

        // 先把与该城市相连的火车、飞机边都标记为无效，
        // 再把排在它后面的城市编号整体减一
        removeCityFromGraph(trainGraph, index);
        removeCityFromGraph(planeGraph, index);

        for (int i = index; i < cities.size_() - 1; i++) {
            strcpy(cities[i].name, cities[i + 1].name);
        }
        cities.pop_back();

        // 城市编号改变了，所以邻接表必须按新编号重新挂一遍
        trainGraph.rebuildAdj(cities.size_());
        planeGraph.rebuildAdj(cities.size_());
        return true;
    }

    /*
     * 添加一段班次。
     * mode：1=火车，2=飞机；depart/arriveClock 都是 0~1439 的分钟数。
     * 失败时 err 指向一条中文原因。
     */
    bool addRoute(int mode, const char* no, const char* from, const char* to,
                  int depart, int arriveClock, int price, const char*& err) {
        if (mode != 1 && mode != 2) {
            err = "交通工具只能是火车或飞机";
            return false;
        }
        RouteGraph& graph = (mode == 1 ? trainGraph : planeGraph);

        if (no[0] == '\0' || strlen(no) >= NO_LEN) {
            err = "班次号不能为空，也不能太长";
            return false;
        }
        int fromId = findCity(from);
        int toId = findCity(to);
        if (fromId < 0 || toId < 0) {
            err = "起点或终点城市不存在";
            return false;
        }
        if (fromId == toId) {
            err = "起点和终点不能是同一座城市";
            return false;
        }
        if (graph.hasNo(no)) {
            err = "该班次号已经存在";
            return false;
        }
        if (depart < 0 || depart >= 1440 || arriveClock < 0 || arriveClock >= 1440) {
            err = "时刻超出范围";
            return false;
        }
        if (price <= 0) {
            err = "票价必须大于 0";
            return false;
        }

        // 到达时刻不晚于发车时刻，就当作第二天到达
        int duration = arriveClock - depart;
        if (duration <= 0) duration += 1440;

        Edge e;
        e.from = fromId;
        e.to = toId;
        strcpy(e.no, no);
        e.depart = depart;
        e.duration = duration;
        e.price = price;
        e.valid = true;

        graph.edges.push_back(e);
        graph.rebuildAdj(cities.size_());
        return true;
    }

    bool removeRoute(int mode, const char* no) {
        RouteGraph& graph = (mode == 1 ? trainGraph : planeGraph);
        if (!graph.removeByNo(no)) return false;
        graph.rebuildAdj(cities.size_());
        return true;
    }

    /*
     * 读文本文件：
     *   CITY  北京
     *   TRAIN G101 北京 郑州 08:00 10:30 309
     *   PLANE CA1001 北京 广州 09:00 12:20 1100
     * 以 # 开头的行是注释；CITY 要写在引用它的班次前面。
     */
    bool loadFromFile(const char* path) {
        ifstream fin(path);
        if (!fin) return false;         // 文件打不开，保留原来的内容
        clearAll();

        char kind[16];
        while (fin >> kind) {
            if (kind[0] == '#') {
                fin.ignore(10000, '\n');   // 跳过这一行注释
                continue;
            }
            if (strcmp(kind, "CITY") == 0) {
                char name[NAME_LEN + 32];
                if (!(fin >> name) || !addCity(name)) {
                    cout << "导入失败：CITY 记录不完整、重名或城市名过长。\n";
                    clearAll();
                    return false;
                }
            } else if (strcmp(kind, "TRAIN") == 0 || strcmp(kind, "PLANE") == 0) {
                char no[64], from[64], to[64], departText[32], arriveText[32];
                int price = 0;
                if (!(fin >> no >> from >> to >> departText >> arriveText >> price)) {
                    cout << "导入失败：班次记录不完整。\n";
                    clearAll();
                    return false;
                }
                int depart = 0, arriveClock = 0;
                if (!parseTime(departText, depart) || !parseTime(arriveText, arriveClock)) {
                    cout << "导入失败：时间格式应为 HH:MM。\n";
                    clearAll();
                    return false;
                }
                int mode = (strcmp(kind, "TRAIN") == 0 ? 1 : 2);
                const char* err = "";
                if (!addRoute(mode, no, from, to, depart, arriveClock, price, err)) {
                    cout << "导入失败：" << err << "（" << no << "）。\n";
                    clearAll();
                    return false;
                }
            } else {
                cout << "导入失败：未知的记录类型 " << kind << "。\n";
                clearAll();
                return false;
            }
        }
        return true;
    }

    bool saveToFile(const char* path) const {
        ofstream fout(path);
        if (!fout) return false;

        for (int i = 0; i < cities.size_(); i++) {
            fout << "CITY " << cities[i].name << "\n";
        }
        saveGraph(fout, trainGraph, "TRAIN");
        saveGraph(fout, planeGraph, "PLANE");
        return true;
    }

private:
    void removeCityFromGraph(RouteGraph& graph, int index) {
        for (int i = 0; i < graph.edges.size_(); i++) {
            Edge& e = graph.edges[i];
            if (!e.valid) continue;
            if (e.from == index || e.to == index) {
                e.valid = false;
            } else {
                if (e.from > index) e.from--;
                if (e.to > index) e.to--;
            }
        }
    }

    void saveGraph(ofstream& fout, const RouteGraph& graph, const char* kind) const {
        for (int i = 0; i < graph.edges.size_(); i++) {
            const Edge& e = graph.edges[i];
            if (!e.valid) continue;
            char departBuf[6], arriveBuf[6];
            makeTime(e.depart, departBuf);
            makeTime((e.depart + e.duration) % 1440, arriveBuf);
            fout << kind << " " << e.no << " "
                 << cities[e.from].name << " " << cities[e.to].name << " "
                 << departBuf << " " << arriveBuf << " " << e.price << "\n";
        }
    }
};

// ---------------------------------------------------------------------------
// 以下是终端显示和小型交互函数
// ---------------------------------------------------------------------------

/* 打印“当日/次日/第 n 天 HH:MM”；绝对分钟数从查询当天的 00:00 起算 */
void printAbsTime(int absoluteMinute) {
    int day = absoluteMinute / 1440;
    int minute = absoluteMinute % 1440;
    char buf[6];
    makeTime(minute, buf);
    if (day == 0) cout << "当日 ";
    else if (day == 1) cout << "次日 ";
    else cout << "第" << day + 1 << "天 ";
    cout << buf;
}

void printDuration(int minutes) {
    int hours = minutes / 60;
    int mins = minutes % 60;
    if (hours > 0) {
        cout << hours << " 小时";
        if (mins > 0) cout << " " << mins << " 分钟";
    } else {
        cout << mins << " 分钟";
    }
}

void printDataSummary(const TransportSystem& sys) {
    int trainCount = 0, planeCount = 0;
    for (int i = 0; i < sys.trainGraph.edges.size_(); i++) {
        if (sys.trainGraph.edges[i].valid) trainCount++;
    }
    for (int i = 0; i < sys.planeGraph.edges.size_(); i++) {
        if (sys.planeGraph.edges[i].valid) planeCount++;
    }
    cout << "当前路网：" << sys.cities.size_() << " 个城市，"
         << trainCount << " 条火车班次，" << planeCount << " 条飞机航班。\n";
}

void printCities(const TransportSystem& sys) {
    cout << "\n---------------- 城市列表 ----------------\n";
    if (sys.cities.size_() == 0) {
        cout << "（暂无城市）\n";
        return;
    }
    for (int i = 0; i < sys.cities.size_(); i++) {
        cout << "  " << i + 1 << ". " << sys.cities[i].name << "\n";
    }
}

void printGraph(const TransportSystem& sys, const RouteGraph& graph) {
    int printed = 0;
    for (int i = 0; i < graph.edges.size_(); i++) {
        const Edge& e = graph.edges[i];
        if (!e.valid) continue;
        char departBuf[6], arriveBuf[6];
        makeTime(e.depart, departBuf);
        makeTime((e.depart + e.duration) % 1440, arriveBuf);
        cout << "  " << e.no << "  "
             << sys.cities[e.from].name << " -> " << sys.cities[e.to].name
             << "  " << departBuf << " - " << arriveBuf << "  ";
        printDuration(e.duration);
        cout << "  " << e.price << " 元\n";
        printed++;
    }
    if (printed == 0) cout << "  （暂无）\n";
}

void printTimetables(const TransportSystem& sys) {
    cout << "\n---------------- 火车时刻表 ----------------\n";
    printGraph(sys, sys.trainGraph);
    cout << "\n---------------- 飞机航班表 ----------------\n";
    printGraph(sys, sys.planeGraph);
}

/* 以下四个函数负责从键盘读入；读不到（例如输入结束）时返回 false */
bool askInt(const char* prompt, int& value) {
    while (true) {
        cout << prompt;
        if (cin >> value) return true;
        if (cin.eof()) return false;
        cin.clear();
        cin.ignore(10000, '\n');
        cout << "输入不是整数，请重新输入。\n";
    }
}

bool askWord(const char* prompt, char* buf) {
    cout << prompt;
    if (cin >> buf) return true;
    if (!cin.eof()) {
        cin.clear();
        cin.ignore(10000, '\n');
    }
    return false;
}

bool askTime(const char* prompt, int& minutes) {
    while (true) {
        char text[32];
        if (!askWord(prompt, text)) return false;
        if (parseTime(text, minutes)) return true;
        cout << "时间格式应为 HH:MM，例如 08:30。\n";
    }
}

/* 把内存中的路网写回当前数据文件；失败只提示，不退出程序 */
void saveCurrent(TransportSystem& sys) {
    if (sys.saveToFile(sys.dataFile)) {
        cout << "（已保存到 " << sys.dataFile << "）\n";
    } else {
        cout << "（保存失败：请检查文件是否被占用或目录是否可写）\n";
    }
}

/*
 * 一次咨询：
 * 读起点、终点、交通方式、最优原则、出发时刻；
 * 调用对应图的 shortestPath，再把方案按顺序打印成可读的行程。
 */
/**
 * 运行查询函数，根据用户输入的起点、终点、交通工具和最优原则，查询最优路线
 * @param sys 交通系统对象，包含城市和交通工具信息
 * @return 返回执行状态，true表示成功执行，false表示用户取消操作
 */
bool runQuery(const TransportSystem& sys) {
    char fromName[256], toName[256];  // 存储起点和终点城市名称的字符数组
    // 获取起点城市名称，如果用户取消输入则返回false
    if (!askWord("\n起点城市: ", fromName)) return false;
    // 查找起点城市在系统中的索引
    int from = sys.findCity(fromName);
    if (from < 0) {
        cout << "找不到起点城市“" << fromName << "”。\n";
        return true;
    }

    if (!askWord("终点城市: ", toName)) return false;
    int to = sys.findCity(toName);
    if (to < 0) {
        cout << "找不到终点城市“" << toName << "”。\n";
        return true;
    }
    if (from == to) {
        cout << "起点和终点相同，不需要乘车。\n";
        return true;
    }

    int mode = 0;
    if (!askInt("交通工具（1=火车，2=飞机）: ", mode)) return false;
    if (mode != 1 && mode != 2) {
        cout << "交通工具只能选 1 或 2。\n";
        return true;
    }

    int criterion = 0;
    if (!askInt("最优原则（1=最快到达，2=最省钱，3=最少中转）: ", criterion)) return false;
    if (criterion < FASTEST || criterion > FEWEST) {
        cout << "最优原则只能选 1、2 或 3。\n";
        return true;
    }

    int startTime = 0;
    if (!askTime("出发时间（HH:MM，例如 08:00）: ", startTime)) return false;

    const RouteGraph& graph = (mode == 1 ? sys.trainGraph : sys.planeGraph);
    PlanResult result = graph.shortestPath(from, to, startTime, criterion);
    if (!result.found) {
        cout << "\n没有可用的" << modeName(mode) << "路线。\n";
        return true;
    }

    cout << "\n==================== 最优方案 ====================\n";
    cout << "行程：" << sys.cities[from].name << " -> " << sys.cities[to].name
         << "    交通工具：" << modeName(mode)
         << "    原则：" << criterionName(criterion) << "\n";
    cout << "到达时刻：";
    printAbsTime(result.arrive);
    cout << "    总耗时（含候车）：";
    printDuration(result.arrive - startTime);
    cout << "\n";

    int currentTime = startTime;
    int totalWait = 0;
    int totalRide = 0;

    for (int i = 0; i < result.edgeIds.size_(); i++) {
        const Edge& e = graph.edges[result.edgeIds[i]];
        int departAbs = nextDeparture(currentTime, e.depart);
        int wait = departAbs - currentTime;
        int arriveAbs = departAbs + e.duration;

        totalWait += wait;
        totalRide += e.duration;

        if (i == 0) {
            cout << "  出发前候车："; printDuration(wait); cout << "\n";
        } else {
            cout << "  在 " << sys.cities[e.from].name << " 中转，候车：";
            printDuration(wait); cout << "\n";
        }
        cout << "  第 " << i + 1 << " 程：乘坐 " << e.no
             << "（" << modeName(mode) << "）从 "
             << sys.cities[e.from].name << " 到 "
             << sys.cities[e.to].name << "\n";
        cout << "          ";
        printAbsTime(departAbs);
        cout << " 出发，";
        printAbsTime(arriveAbs);
        cout << " 到达，历时 ";
        printDuration(e.duration);
        cout << "，票价 " << e.price << " 元\n";

        currentTime = arriveAbs;
    }

    cout << "--------------------------------------------------\n";
    cout << "总花费：" << result.cost << " 元    乘车 "
         << result.rides << " 程    中转 " << result.rides - 1 << " 次\n";
    cout << "其中候车合计："; printDuration(totalWait);
    cout << "，乘车合计："; printDuration(totalRide); cout << "\n";
    return true;
}

/* 从键盘添加城市，成功后写回文件 */
void menuAddCity(TransportSystem& sys) {
    char name[256];
    if (!askWord("\n新城市名称: ", name)) return;
    if (!sys.addCity(name)) {
        cout << "添加失败：城市已存在，或名称过长。\n";
        return;
    }
    cout << "已添加城市：" << name << "\n";
    saveCurrent(sys);
}

/* 删除城市：与它相连的所有火车、飞机班次会一起删除 */
void menuRemoveCity(TransportSystem& sys) {
    char name[256];
    if (!askWord("\n要删除的城市名称: ", name)) return;
    if (!sys.removeCity(name)) {
        cout << "删除失败：找不到这座城市。\n";
        return;
    }
    cout << "已删除城市 " << name << "，与它相连的所有班次也一并删除。\n";
    saveCurrent(sys);
}

/* 从键盘添加一段班次：火车和飞机共用这个流程 */
void menuAddRoute(TransportSystem& sys) {
    int mode = 0;
    if (!askInt("\n添加哪种班次（1=火车，2=飞机）: ", mode)) return;
    if (mode != 1 && mode != 2) {
        cout << "只能输入 1 或 2。\n";
        return;
    }
    char no[256], from[256], to[256];
    if (!askWord("班次号（例如 G101）: ", no)) return;
    if (!askWord("起点城市: ", from)) return;
    if (!askWord("终点城市: ", to)) return;
    int depart = 0, arriveClock = 0, price = 0;
    if (!askTime("发车时间（HH:MM）: ", depart)) return;
    if (!askTime("到达时间（HH:MM）: ", arriveClock)) return;
    if (!askInt("票价（元，正整数）: ", price)) return;

    const char* err = "";
    if (!sys.addRoute(mode, no, from, to, depart, arriveClock, price, err)) {
        cout << "添加失败：" << err << "\n";
        return;
    }
    char departBuf[6], arriveBuf[6];
    makeTime(depart, departBuf);
    makeTime(arriveClock, arriveBuf);
    cout << "已添加 " << modeName(mode) << " 班次 " << no << "："
         << from << " -> " << to << "，" << departBuf << " - "
         << arriveBuf << "，票价 " << price << " 元。\n";
    saveCurrent(sys);
}

/* 从键盘按班次号删除一段班次，不删除城市 */
void menuRemoveRoute(TransportSystem& sys) {
    int mode = 0;
    if (!askInt("\n删除哪种班次（1=火车，2=飞机）: ", mode)) return;
    if (mode != 1 && mode != 2) {
        cout << "只能输入 1 或 2。\n";
        return;
    }
    char no[256];
    if (!askWord("要删除的班次号: ", no)) return;
    if (!sys.removeRoute(mode, no)) {
        cout << "删除失败：找不到这个班次。\n";
        return;
    }
    cout << "已删除" << modeName(mode) << "班次 " << no << "。\n";
    saveCurrent(sys);
}

/* 从文件重新导入：先装入临时对象，失败时不会破坏当前内存中的路网 */
void menuReload(TransportSystem& sys) {
    TransportSystem temp;
    if (temp.loadFromFile(sys.dataFile)) {
        strcpy(temp.dataFile, sys.dataFile);
        sys = temp;
        cout << "\n已从 " << sys.dataFile << " 重新导入数据。\n";
        printDataSummary(sys);
    } else {
        cout << "\n导入失败，当前内存中的路网保持不变。\n";
    }
}

/* 程序启动时先找当前目录的 data.txt；没有就找 presentation/data.txt */
bool loadInitialData(TransportSystem& sys) {
    const char* paths[2] = {"data.txt", "presentation/data.txt"};
    for (int i = 0; i < 2; i++) {
        TransportSystem temp;
        if (temp.loadFromFile(paths[i])) {
            strcpy(temp.dataFile, paths[i]);
            sys = temp;
            return true;
        }
    }
    strcpy(sys.dataFile, "data.txt");
    return false;
}

int main() {
    TransportSystem sys;
    if (loadInitialData(sys)) {
        cout << "已从 " << sys.dataFile << " 导入数据。\n";
    } else {
        cout << "未找到可用的 data.txt，当前路网为空；可以先添加城市和班次，或运行 run.bat。\n";
    }

    while (true) {
        cout << "\n================ 全国交通咨询模拟 ================\n";
        printDataSummary(sys);
        cout << "  1. 查询最优方案\n";
        cout << "  2. 查看城市\n";
        cout << "  3. 查看时刻表\n";
        cout << "  4. 添加城市\n";
        cout << "  5. 删除城市\n";
        cout << "  6. 添加班次（火车/飞机）\n";
        cout << "  7. 删除班次\n";
        cout << "  8. 从文件重新导入\n";
        cout << "  9. 保存当前数据到文件\n";
        cout << "  0. 退出\n";

        int choice = -1;
        if (!askInt("请选择功能（0-9）: ", choice)) break;
        if (choice == 1) {
            runQuery(sys);
        } else if (choice == 2) {
            printCities(sys);
        } else if (choice == 3) {
            printTimetables(sys);
        } else if (choice == 4) {
            menuAddCity(sys);
        } else if (choice == 5) {
            menuRemoveCity(sys);
        } else if (choice == 6) {
            menuAddRoute(sys);
        } else if (choice == 7) {
            menuRemoveRoute(sys);
        } else if (choice == 8) {
            menuReload(sys);
        } else if (choice == 9) {
            saveCurrent(sys);
        } else if (choice == 0) {
            cout << "退出程序。\n";
            return 0;
        } else {
            cout << "没有这个选项，请输入 0 到 9。\n";
        }
    }
    return 0;
}
