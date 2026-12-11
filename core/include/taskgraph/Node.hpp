#pragma once
#include <list>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "taskgraph/ConnectionInfo.hpp"
#include "taskgraph/Error.hpp"
#include "taskgraph/NodeData.hpp"
#include "taskgraph_export.h"
namespace tg {
/** \brief 端口方向。输入和输出分开计数。
 */
enum class PortType { In, Out };

/** \brief 输入槽露面方式：画布端口或属性表（两者等价）。
 */
enum class InputPresentation { Port, Property };

/** \brief 属性编辑器提示；Auto 由属性值类型决定。
 */
enum class PropertyEditor { Auto, Integer, Double, Text, File, Directory, Enum };

/** \brief 属性在界面里的落点：属性表或端口上的类型选择器。 */
enum class PropertyPlacement { Table, Port };

/** \brief 可选的双语属性说明；悬停属性行时按当前语言显示。
 *
 *  由节点作者在代码里声明，随节点构造重建，不进工程存档。空串表示没有说明。
 */
struct PropertyText {
  std::string description_en; /**< 英文说明；空表示没有。 */
  std::string description_zh; /**< 中文说明；空表示没有。 */
};

/** \brief 属性提示：编辑器样式、数值范围/步进与路径语义。
 *
 *  choices 存枚举标签，枚举值以 int 下标存进 PropertyValue；下标只在本进程内
 *  使用，存盘按 choice_ids 里的稳定身份写，读盘再找回当前下标。两者按位置
 *  一一对应，永远等长。
 *  is_project_path 为真时 string 属性在存盘时参与工程相对路径换算。
 */
struct PropertyHints {
  PropertyEditor editor = PropertyEditor::Auto;
  double min = 0.0;  /**< 数值下限；editor 非数值类时忽略。 */
  double max = 0.0;  /**< 数值上限；editor 非数值类时忽略。 */
  double step = 0.0; /**< 步进；<= 0 用默认。 */
  int decimals = -1; /**< 小数位数；< 0 用默认。 */
  std::vector<std::string> choices; /**< Enum 标签，值存 int 下标。 */
  /** \brief 与 choices 对齐的稳定身份；存盘写这里，不写下标。 */
  std::vector<std::string> choice_ids;

  /** \brief 是否按枚举解释：编辑器是 Enum 且至少有一个标签。 */
  bool isEnum() const {
    return editor == PropertyEditor::Enum && !choices.empty();
  }

  /** \brief 枚举下标对应的稳定身份；下标非法时返回空串。 */
  const std::string& choiceId(int index) const {
    static const std::string kEmpty;
    if (index < 0 || static_cast<std::size_t>(index) >= choice_ids.size()) {
      return kEmpty;
    }
    return choice_ids[static_cast<std::size_t>(index)];
  }

  /** \brief 稳定身份对应的当前下标；找不到时返回 -1。 */
  int choiceIndexById(const std::string& id) const {
    for (std::size_t index = 0; index < choice_ids.size(); ++index) {
      if (choice_ids[index] == id) {
        return static_cast<int>(index);
      }
    }
    return -1;
  }

  /** \brief 枚举定义是否满足对齐约束：标签为空时身份也为空；否则等长、
   *  身份非空且互不重复。 */
  bool hasValidChoices() const {
    if (choices.empty()) {
      return choice_ids.empty();
    }
    if (choice_ids.size() != choices.size()) {
      return false;
    }
    for (std::size_t index = 0; index < choice_ids.size(); ++index) {
      if (choice_ids[index].empty()) {
        return false;
      }
      for (std::size_t other = index + 1; other < choice_ids.size(); ++other) {
        if (choice_ids[index] == choice_ids[other]) {
          return false;
        }
      }
    }
    return true;
  }

  PropertyPlacement placement =
      PropertyPlacement::Table;   /**< 画在属性表还是端口类型行。 */
  bool is_project_path = true;    /**< string 是否按工程相对路径存。 */
  PropertyText text;              /**< 悬停说明（双语）；默认空。 */
};

class Graph;

template <typename DataT>
class In;

template <typename T>
class Prop;

/** \brief 图节点：类型化实例（kind + 所属 graph 内唯一的 identifier）。
 *
 *  kind 由注册表或子类声明，固定不变；identifier 是显示名，入图时保证唯一、可改名。
 */
class TASKGRAPH_EXPORT Node : public std::enable_shared_from_this<Node> {
  friend class Graph;

 public:
  /** \brief 一个输入或输出端口。
   *
   *  画布用对象地址作为引脚身份。端口只在基类里创建，地址在节点存活期间保持不变。
   *  id / caption 表示功能含义；data_type 表示类型（兼容、可选色形；无色则 UI 哈希 id）。
   */
  struct Port {
    Node* node = nullptr;
    unsigned int index = 0;
    bool is_output = false;
    std::string id;
    std::string caption;
    NodeDataType data_type;
  };

  /** \brief 端口惰性代理（Proxy）：按方向与下标解析为 Port*。
   *
   *  用于 node->outport.caption_name 写法，成员名与界面功能名一致。
   */
  class PortRef {
   public:
    PortRef(Node* node, PortType port_type, unsigned int index)
        : _node(node), _port_type(port_type), _index(index) {}

    const Port* get() const {
      if (_node == nullptr) {
        return nullptr;
      }
      if (_port_type == PortType::Out) {
        return _node->outputPort(_index);
      }
      return _node->inputPort(_index);
    }

    operator const Port*() const { return get(); }

    Node* node() const { return _node; }

    unsigned int index() const { return _index; }

   private:
    Node* _node = nullptr;
    PortType _port_type = PortType::In;
    unsigned int _index = 0;
  };

  class Property {
   public:
    std::string name;
    PropertyValue value;
    /** \brief 绑定的固定输入下标；原生属性为 kNativePropertyInputIndex。 */
    int bound_input_index = kNativePropertyInputIndex;
    /** \brief 编辑器/范围/枚举/路径语义提示。 */
    PropertyHints hints;
  };

  /** \brief 条件节点的执行出口：指向本节点与分支下标（0=then，1=else）。
   *
   *  只用于 Graph::connectControl / disconnectControl，不携带数据，也不出现在端口表里。
   */
  struct ExecOut {
    Node* node = nullptr;
    int branch = 0;
  };

  // 原生属性（非输入槽绑定）在 Property::bound_input_index 上的标记。
  static constexpr int kNativePropertyInputIndex = -1;

  Node() = default;
  virtual ~Node() = default;
  Node(const Node&) = delete;
  Node& operator=(const Node&) = delete;
  Node(Node&&) = delete;
  Node& operator=(Node&&) = delete;

 public:
  virtual void compute();

  /** \brief 执行本节点一次：先 pull 输入端口，再 compute 并记录日志。
   *
   *  由 lowered taskflow 任务的 lambda 调用；不再向下游推送数据，下游由控制边调度。
   */
  void execute();

  /** \brief 是否 lower 成 taskflow 条件任务。默认 false。
   *
   *  BranchNode 覆写为 true；分支目标由 Graph 在 lower 时按控制边建立。
   */
  virtual bool isConditionNode() const { return false; }

  /** \brief 条件分支的 exec 输出短文案（branch 0=then，1=else）。 */
  virtual const char* execOutputCaption(int branch) const {
    return branch == 1 ? "else" : "then";
  }

  /** \brief 条件分支的 exec 输出悬停提示。 */
  virtual const char* execOutputTooltip(int branch) const {
    return branch == 1 ? "Else" : "Then";
  }

  /** \brief 是否是图唯一控制入口（Start）。默认 false。
   *
   *  StartNode 覆写为 true；lower 把它降成条件任务（多后继返回全部下标），使普通
   *  控制出边成为弱依赖，从而启动图里的根与循环入口。Start 不是分支源，
   *  isConditionNode 仍为 false。
   */
  virtual bool isStartNode() const { return false; }

  /** \brief 条件任务返回的分支下标（0=then，1=else）。默认 0。
   *
   *  BranchNode 覆写为「谓词 ? 0 : 1」。在 execute 完成后调用。
   */
  virtual int conditionIndex() const { return 0; }

  /** \brief 一次 run 开始前的重置钩子，默认空实现。
   *
   *  Graph 提交 run 之前在调用线程对本图所有节点各调用一次；循环节点在这里
   *  重置迭代计数/累加器，配置属性不在这里改。
   */
  virtual void onRunStart() {}

  /** \brief 是否纯数据源：只在 pull 时产出数据，不参与 lower 与控制边。
   *
   *  VariableGetNode 覆写为 true。纯数据源没有 exec 引脚，也不能出现在控制边
   *  两端；它发出的数据边不要求控制路径。
   */
  virtual bool isPureDataSource() const { return false; }

  /** \brief 是否读取图级变量（Variables 面板据此同步改名/改类型）。 */
  virtual bool isVariableReader() const { return false; }

  /** \brief 是否写入图级变量。 */
  virtual bool isVariableWriter() const { return false; }

  /** \brief 该节点引用的图级变量名；不引用变量时返回空串。 */
  virtual std::string variableName() const { return {}; }

  /** \brief 变量表改名时同步写入引用节点的变量名。 */
  virtual void setVariableName(std::string) {}

  /** \brief 上游写入入端口（Template Method）：先同步绑定属性，再交给子类。
   *
   *  属性表与画布是立即模式 Observer（每帧 pull）；必须保持属性与端口同一份语义。
   */
  void setInPortData(unsigned int index, std::shared_ptr<NodeData> data);

  virtual std::shared_ptr<NodeData> getOutPortData(unsigned int) = 0;

  /** \brief 某一方向的端口个数。
   *  \param[in] port_type 输入或输出。
   *  \return 该方向的端口个数。基类返回 0，具体节点按自己的端口覆盖。
   *
   *  不要在这个函数里调用 inputPortCount、outputPortCount、inputPort 或
   *  outputPort，那些函数会回来调用本函数。
   */
  virtual unsigned int nFixedPorts(PortType port_type) const;

  /** \brief 某个端口的数据类型。
   *  \param[in] port_type 输入或输出。
   *  \param[in] index 该方向上的端口号。
   *  \return 该端口的类型。没有对应数据类型时返回空的 NodeDataType。
   */
  virtual NodeDataType fixedDataType(PortType port_type, unsigned int index) const;

  /** \brief 某个端口在节点内的稳定 id。
   *  \param[in] port_type 输入或输出。
   *  \param[in] index 该方向上的端口号。
   *  \return 功能 id 字符串；没有时返回空串。
   */
  virtual const char* fixedPortId(PortType port_type, unsigned int index) const;

  /** \brief 某个端口的功能名（画布主标签）。
   *  \param[in] port_type 输入或输出。
   *  \param[in] index 该方向上的端口号。
   *  \return 功能名；没有时返回空串，界面不画字。
   */
  virtual const char* fixedPortCaption(PortType port_type,
                                       unsigned int index) const;

  /** \brief 某个端口的可选双语说明（悬停属性行时显示）。
   *  \param[in] port_type 输入或输出。
   *  \param[in] index 该方向上的端口号。
   *  \return 双语说明；没有时返回空字段。
   */
  virtual PropertyText fixedPortDescription(PortType port_type,
                                            unsigned int index) const;

  /** \brief 该端口绑定的类型切换属性下标；-1 表示该端口没有类型选择器。
   *
   *  界面在显示端口类型名时，如果返回有效下标，就把类型名画成下拉框。
   */
  virtual int portTypeProperty(PortType port_type, unsigned int index) const {
    (void)port_type;
    (void)index;
    return -1;
  }

  /** \brief 输入端口数量。
   *  \return 已有输入端口的个数。第一次调用时按 nFixedPorts 生成端口。
   */
  unsigned int inputPortCount() const;

  /** \brief 输出端口数量。
   *  \return 已有输出端口的个数。第一次调用时按 nFixedPorts 生成端口。
   */
  unsigned int outputPortCount() const;

  /** \brief 按下标取输入端口。
   *  \param[in] index 输入端口号。
   *  \return 下标越界时返回空。
   */
  const Port* inputPort(unsigned int index) const;

  /** \brief 按下标取输出端口。
   *  \param[in] index 输出端口号。
   *  \return 下标越界时返回空。
   */
  const Port* outputPort(unsigned int index) const;

  /** \brief 该输入是否以画布端口露面。
   *  \param[in] index 固定输入下标。
   */
  bool isInputShownAsPort(unsigned int index) const;

  /** \brief 该输入是否以属性表露面。
   *  \param[in] index 固定输入下标。
   */
  bool isInputShownAsProperty(unsigned int index) const;

  /** \brief 读输入槽当前露面方式。
   *  \param[in] index 固定输入下标。
   */
  InputPresentation inputPresentation(unsigned int index) const;

  /** \brief 绑定到该输入槽的属性（口/属性模式都存在）。
   *  \param[in] index 固定输入下标。
   */
  std::shared_ptr<Property> inputProperty(unsigned int index) const;

  /** \brief 该输入是否允许改为属性露面。默认允许。
   *  \param[in] index 固定输入下标。
   *  \return 允许改为属性时返回 true。
   */
  virtual bool allowsPropertyPresentation(unsigned int index) const {
    (void)index;
    return true;
  }

  /** \brief 输入槽在属性露面且无上游数据时的默认值。
   *
   *  默认按输入数据类型给：int→0、double→0.0、bool→false、其余空串。
   *  \param[in] index 固定输入下标。
   *  \return 该输入绑定属性的默认值。
   */
  virtual PropertyValue defaultInputPropertyValue(unsigned int index) const;

  /** \brief 设置输入槽露面方式（不断边；断边由 Graph 负责）。
   *  \param[in] index 固定输入下标。
   *  \param[in] presentation 端口或属性。
   *  \return 节点没有固定输入、下标非法或不允许改属性时返回 false。
   */
  bool setInputPresentation(unsigned int index, InputPresentation presentation);

  /** \brief 属性改变后按 fixedDataType 原地刷新端口类型。
   *
   *  只更新已建端口的 data_type，不重建 Port（保持 PinId 指针稳定）。
   *  \return 有端口类型变化时返回 true；端口尚未建立时返回 false。
   */
  bool refreshPortTypes();

  /** \brief 从本节点连出去的边。
   *  \return Graph::connect 写进 `_next` 的连边。用 list 保存，元素地址可当作连线身份。
   */
  const std::list<ConnectionInfo>& outgoing() const { return _next; }

  /** \brief 连到本节点的入边。
   *  \return Graph::connect 写进 `_previous` 的连边。
   */
  const std::list<ConnectionInfo>& incoming() const { return _previous; }

  const std::string& getName() const { return _name; }

  /** \brief 所属图；未入图时为 null。
   *
   *  变量 Get/Set 从这张图读变量表与运行期存储。
   */
  Graph* owningGraph() const { return _graph; }

  /** \brief 节点类型 id（kind）；由注册表或构造函数声明，固定不变。 */
  const std::string& typeId() const { return _type_id; }

  /** \brief 设置节点类型 id（kind）；创建时由工厂或注册表写入。
   *  \param[in] type_id 类型 id。
   */
  void setTypeId(std::string type_id) { _type_id = std::move(type_id); }

  /** \brief 用户给这个具体节点写的备注。
   *  \return 备注文本；没有备注时为空串。
   */
  const std::string& remark() const { return _remark; }

  /** \brief 设置用户备注；空串表示没有备注。
   *  \param[in] remark 备注文本。
   */
  void setRemark(std::string remark) { _remark = std::move(remark); }

  /** \brief 设置节点显示名；任务名在下一次 lower 时跟随。
   *  \param[in] name 新名称。
   */
  virtual void setName(std::string name) { _name = std::move(name); }

  std::shared_ptr<Property> addProperty(std::string name, PropertyValue property) {
    return addProperty(std::move(name), std::move(property), PropertyHints{});
  }

  /** \brief 添加原生属性并附带编辑器提示。
   *  \param[in] name 属性名（属性表左列）。
   *  \param[in] property 初值。
   *  \param[in] hints 编辑器/范围/枚举/路径提示。
   *  \return 新登记的原生属性。
   */
  std::shared_ptr<Property> addProperty(std::string name, PropertyValue property,
                                        PropertyHints hints) {
    if (!hints.hasValidChoices()) {
      throw NodeError("property '" + name +
                      "' has invalid enum choices: choice_ids must align with "
                      "choices, be non-empty and unique");
    }
    if (hints.isEnum()) {
      const auto* index = std::get_if<int>(&property);
      if (index == nullptr || *index < 0 ||
          static_cast<std::size_t>(*index) >= hints.choices.size()) {
        throw NodeError("property '" + name +
                        "' has an initial value outside its enum choices");
      }
    }
    Property prop;
    prop.name = std::move(name);
    prop.value = std::move(property);
    prop.hints = std::move(hints);
    prop.bound_input_index = kNativePropertyInputIndex;
    auto prop_ptr = std::make_shared<Property>(std::move(prop));
    _properties.push_back(prop_ptr);
    return prop_ptr;
  }

  void setProperty(int index, PropertyValue value) {
    if (!acceptsEdits()) {
      return;
    }
    _properties[index]->value = std::move(value);
    refreshPortTypes();
  }

  /** \brief 把这只输入改绑成常量（Facade 转到所属 Graph）。
   *
   *  手写调用写出 DataT，与 connect<DataT> 相同。断入边、改为属性露面，再注入载荷。
   *  In 不属于本节点或下标非法时返回 false。
   *  定义在 Graph.hpp 末尾：断边必须调用已完整的 Graph。
   */
  template <typename DataT>
  bool setProperty(const In<DataT>& in, const typename DataT::Payload& value);

  /** \brief 写入还没有输入槽的配置。Prop 不属于本节点时返回 false。 */
  template <typename T>
  bool setProperty(const Prop<T>& prop, const T& value);

  /** \brief 原生属性列表（不含输入槽绑定属性）。 */
  const std::vector<std::shared_ptr<Property>>& getProperties() const {
    return _properties;
  }

  /** \brief 属性表项：原生属性 + 全部输入槽绑定属性（口模式只读，属性模式可改）。 */
  std::vector<std::shared_ptr<Property>> getEditableProperties() const;

 protected:
  /** \brief 子类接收上游 NodeData（由 setInPortData 调用）。 */
  virtual void onSetInPortData(unsigned int index,
                               std::shared_ptr<NodeData> data) = 0;

 private:
  void ensurePorts() const;
  void ensureInputBindings() const;
  /** \brief 所属图正在跑时拒绝改属性，避免和 worker 同时写。 */
  bool acceptsEdits() const;
  void syncInputPropertyFromData(unsigned int index,
                                 std::shared_ptr<NodeData> data);
  /** \brief 按入边从上游拉取端口输入；无入边的端口写入 nullptr 清掉旧值。
   *
   *  属性露面的输入不拉取，compute 直接读绑定属性。每次 compute 前调用。
   */
  void pullIncoming();

  std::list<ConnectionInfo> _previous;
  std::list<ConnectionInfo> _next;
  mutable bool _ports_ready = false;
  mutable std::vector<std::unique_ptr<Port>> _inputs;
  mutable std::vector<std::unique_ptr<Port>> _outputs;
  mutable std::vector<InputPresentation> _input_presentations;
  mutable std::vector<std::shared_ptr<Property>> _input_properties;
  std::string _name;
  std::string _type_id;
  std::string _remark;
  std::vector<std::shared_ptr<Property>> _properties;
  // 所属图。addNode 用它拒绝重复入图，setProperty 用它找断边入口；removeNode 与 Graph 析构清空。
  Graph* _graph = nullptr;
};

/** \brief 带数据类型的输出端口代理（Proxy）。
 *
 *  手写 connect<DataT> 用它在编译期固定数据类型。只提供 get()，
 *  不隐式转成 Port*，类型不一致时不能落到运行时 connect。
 *  DataT 只参与编译期核对；运行时仍由 canConnect 比较端口 data id。
 *  nodeData() 按 DataT 取出该口算出的数据，手写代码不再按下标转型。
 */
template <typename DataT>
class Out {
 public:
  using Data = DataT;

  Out(Node* node, unsigned int index)
      : _node(node), _index(index), _ref(node, PortType::Out, index) {}

  const Node::Port* get() const { return _ref.get(); }

  /** \brief 取出该输出端口上的 DataT。
   *
   *  尚未计算、端口不存在或运行时类型不符时返回空。调用方保持这份
   *  shared_ptr 再读载荷，避免临时对象销毁后引用悬空。
   */
  std::shared_ptr<DataT> nodeData() const {
    if (_node == nullptr) {
      return nullptr;
    }
    return std::dynamic_pointer_cast<DataT>(_node->getOutPortData(_index));
  }

 private:
  Node* _node = nullptr;
  unsigned int _index = 0;
  Node::PortRef _ref;
};

/** \brief 带数据类型的输入端口代理（Proxy）。
 *
 *  这是项里的一个位置，不持有载荷。与 Out 成对，供 connect<DataT> 核对类型。
 *  拷贝只用于成员初始化；赋值会把位置改指向，因此删除。改绑走 Node::setProperty。
 */
template <typename DataT>
class In {
 public:
  using Data = DataT;

  In(Node* node, unsigned int index) : _ref(node, PortType::In, index) {}

  In(const In&) = default;
  In& operator=(const In&) = delete;

  const Node::Port* get() const { return _ref.get(); }

  Node* node() const { return _ref.node(); }

  unsigned int index() const { return _ref.index(); }

 private:
  Node::PortRef _ref;
};

/** \brief 还没有输入槽的配置（Proxy 到原生 Property）。
 *
 *  声明时登记到节点。T 只限 int、double、string、bool。不提供赋值，写入走 Node::setProperty。
 */
template <typename T>
class Prop {
 public:
  Prop(Node* node, std::string name, T initial) {
    static_assert(std::is_same_v<T, int> || std::is_same_v<T, double> ||
                      std::is_same_v<T, std::string> ||
                      std::is_same_v<T, bool>,
                  "Prop only accepts int, double, string, or bool");
    if (node == nullptr) {
      return;
    }
    _property = node->addProperty(std::move(name), std::move(initial));
  }

  Prop(const Prop&) = delete;
  Prop& operator=(const Prop&) = delete;
  Prop& operator=(const T&) = delete;

  const T& get() const { return std::get<T>(_property->value); }

 private:
  friend class Node;

  std::shared_ptr<Node::Property> _property;
};

template <typename T>
bool Node::setProperty(const Prop<T>& prop, const T& value) {
  if (prop._property == nullptr || !acceptsEdits()) {
    return false;
  }
  for (const auto& stored : _properties) {
    if (stored == prop._property) {
      stored->value = value;
      return true;
    }
  }
  return false;
}

}  // namespace tg
