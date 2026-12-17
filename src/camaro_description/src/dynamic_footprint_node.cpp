#include "camaro_description/dynamic_footprint.hpp"

namespace camaro_nav
{

DynamicFootprintNode::DynamicFootprintNode(const rclcpp::NodeOptions & options)
: Node("dynamic_footprint_node", options)
{
  // ── Declara e lê parâmetros ──
  this->declare_parameter("wheelbase",          0.71);
  this->declare_parameter("half_width",         0.33);
  this->declare_parameter("half_length_front",  0.60);
  this->declare_parameter("half_length_rear",   0.60);
  this->declare_parameter("rear_axle_offset",   0.335);
  this->declare_parameter("safety_margin",      0.05);
  this->declare_parameter("max_steering_angle", 0.6);
  this->declare_parameter("publish_rate_hz",    10.0);
  this->declare_parameter("local_footprint_topic",  std::string("/local_costmap/footprint"));
  this->declare_parameter("global_footprint_topic", std::string("/global_costmap/footprint"));

  wheelbase_          = this->get_parameter("wheelbase").as_double();
  half_width_         = this->get_parameter("half_width").as_double();
  half_length_front_  = this->get_parameter("half_length_front").as_double();
  half_length_rear_   = this->get_parameter("half_length_rear").as_double();
  rear_axle_offset_   = this->get_parameter("rear_axle_offset").as_double();
  safety_margin_      = this->get_parameter("safety_margin").as_double();
  max_steering_angle_ = this->get_parameter("max_steering_angle").as_double();
  publish_rate_hz_    = this->get_parameter("publish_rate_hz").as_double();
  local_footprint_topic_  = this->get_parameter("local_footprint_topic").as_string();
  global_footprint_topic_ = this->get_parameter("global_footprint_topic").as_string();

  RCLCPP_INFO(get_logger(),
    "DynamicFootprint: wheelbase=%.2f half_width=%.2f front=%.2f rear=%.2f margin=%.2f",
    wheelbase_, half_width_, half_length_front_, half_length_rear_, safety_margin_);

  // ── Subscription: joint_states ──
  joint_state_sub_ = this->create_subscription<sensor_msgs::msg::JointState>(
    "/joint_states", 10,
    std::bind(&DynamicFootprintNode::jointStateCallback, this, std::placeholders::_1));

  // ── Publishers: footprint dinâmico (nav2_costmap_2d assina geometry_msgs/Polygon
  //    no tópico relativo "footprint" dentro de cada namespace de costmap) ──
  auto footprint_qos = rclcpp::QoS(10).transient_local();
  // Tópico vazio desativa a publicação naquele costmap (recomendado deixar o
  // global com footprint fixo: o planejador não lida bem com footprint mudando)
  if (!local_footprint_topic_.empty()) {
    local_footprint_pub_ = this->create_publisher<geometry_msgs::msg::Polygon>(
      local_footprint_topic_, footprint_qos);
  }
  if (!global_footprint_topic_.empty()) {
    global_footprint_pub_ = this->create_publisher<geometry_msgs::msg::Polygon>(
      global_footprint_topic_, footprint_qos);
  }

  RCLCPP_INFO(get_logger(), "DynamicFootprint publicando em: %s, %s",
    local_footprint_topic_.c_str(), global_footprint_topic_.c_str());

  // ── Timer de publicação ──
  auto period = std::chrono::duration<double>(1.0 / publish_rate_hz_);
  timer_ = this->create_wall_timer(
    std::chrono::duration_cast<std::chrono::nanoseconds>(period),
    std::bind(&DynamicFootprintNode::timerCallback, this));
}

// ─────────────────────────────────────────────────────────────
// Callback: lê ângulo de esterço dos joint_states
// ─────────────────────────────────────────────────────────────
void DynamicFootprintNode::jointStateCallback(
  const sensor_msgs::msg::JointState::SharedPtr msg)
{
  double left_angle  = 0.0;
  double right_angle = 0.0;
  bool found_left    = false;
  bool found_right   = false;

  for (size_t i = 0; i < msg->name.size(); ++i) {
    if (msg->name[i] == kSteeringJointLeft) {
      left_angle = msg->position[i];
      found_left = true;
    } else if (msg->name[i] == kSteeringJointRight) {
      right_angle = msg->position[i];
      found_right = true;
    }
  }

  if (found_left && found_right) {
    // Média dos dois ângulos de steering (Ackermann não é idêntico nos dois lados)
    current_steering_angle_ = (left_angle + right_angle) / 2.0;
  } else if (found_left) {
    current_steering_angle_ = left_angle;
  } else if (found_right) {
    current_steering_angle_ = right_angle;
  }

  // Clamp para o limite físico do joint
  current_steering_angle_ = std::clamp(
    current_steering_angle_, -max_steering_angle_, max_steering_angle_);
}

// ─────────────────────────────────────────────────────────────
// Timer: publica o footprint recalculado
// ─────────────────────────────────────────────────────────────
void DynamicFootprintNode::timerCallback()
{
  // Só republica quando o esterço mudou de verdade: cada footprint novo faz
  // o costmap recalcular a inflação, então publicar a 10 Hz sem mudança
  // deixava os custos "piscando" e gastava CPU à toa.
  if (has_published_ &&
    std::abs(current_steering_angle_ - last_published_angle_) < kRepublishThreshold)
  {
    return;
  }
  auto polygon = computeFootprint(current_steering_angle_);
  if (local_footprint_pub_) {
    local_footprint_pub_->publish(polygon);
  }
  if (global_footprint_pub_) {
    global_footprint_pub_->publish(polygon);
  }
  last_published_angle_ = current_steering_angle_;
  has_published_ = true;
}

// ─────────────────────────────────────────────────────────────
// Cálculo do polígono dinâmico
//
// Lógica:
//   - Sem esterço: retângulo simples do chassi + safety_margin
//   - Com esterço: expande as quinas do lado EXTERNO da curva
//     (dianteira e traseira) pelo excedente calculado no arco Ackermann
// ─────────────────────────────────────────────────────────────
geometry_msgs::msg::Polygon DynamicFootprintNode::computeFootprint(
  double steering_angle)
{
  geometry_msgs::msg::Polygon polygon;

  const double margin = safety_margin_;
  const double front  = half_length_front_ + margin;
  const double rear   = -(half_length_rear_ + margin);
  const double width  = half_width_ + margin;

  // Em curva, as quinas do lado EXTERNO varrem uma faixa além da lateral.
  // Curva à esquerda (esterço > 0): lado externo = direita, e vice-versa.
  const auto swing = computeCornerSwing(std::abs(steering_angle));
  double left_front = 0.0, left_rear = 0.0, right_front = 0.0, right_rear = 0.0;
  if (steering_angle > kStraightThreshold) {
    right_front = swing.front;
    right_rear  = swing.rear;
  } else if (steering_angle < -kStraightThreshold) {
    left_front = swing.front;
    left_rear  = swing.rear;
  }

  // ── 4 vértices do polígono (sentido anti-horário) ──
  geometry_msgs::msg::Point32 fl, fr, rr, rl;
  fl.x = front; fl.y = width + left_front;
  fr.x = front; fr.y = -(width + right_front);
  rr.x = rear;  rr.y = -(width + right_rear);
  rl.x = rear;  rl.y = width + left_rear;

  polygon.points = {fl, fr, rr, rl};
  return polygon;
}

// ─────────────────────────────────────────────────────────────
// Quanto as quinas externas passam da lateral do carro em curva
//
// Geometria Ackermann (modelo bicicleta):
//   R = wheelbase / tan(esterço) — raio do EIXO TRASEIRO
//   O centro de giro fica na linha do eixo traseiro, que está
//   rear_axle_offset metros ATRÁS do base_link.
//   Quina externa a uma distância longitudinal dx do eixo traseiro:
//     raio da quina = sqrt(dx² + (R + half_width)²)
//     excedente lateral = raio da quina - (R + half_width)
// ─────────────────────────────────────────────────────────────
DynamicFootprintNode::CornerSwing DynamicFootprintNode::computeCornerSwing(double abs_steering)
{
  if (abs_steering < kStraightThreshold) {
    return {0.0, 0.0};
  }

  const double R = wheelbase_ / std::tan(abs_steering);
  const double outer = R + half_width_;
  const double dx_front = half_length_front_ + rear_axle_offset_;
  const double dx_rear  = half_length_rear_ - rear_axle_offset_;

  CornerSwing swing;
  swing.front = std::hypot(dx_front, outer) - outer;
  swing.rear  = std::hypot(dx_rear, outer) - outer;

  // Clamp: nunca negativo e nunca maior que a largura do carro
  swing.front = std::clamp(swing.front, 0.0, half_width_);
  swing.rear  = std::clamp(swing.rear, 0.0, half_width_);
  return swing;
}

}  // namespace camaro_nav

// ─────────────────────────────────────────────────────────────
// main
// ─────────────────────────────────────────────────────────────
int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  auto node = std::make_shared<camaro_nav::DynamicFootprintNode>();
  rclcpp::spin(node);
  rclcpp::shutdown();
  return 0;
}