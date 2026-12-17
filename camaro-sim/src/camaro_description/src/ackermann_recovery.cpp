#include "camaro_description/ackermann_recovery.hpp"
#include <pluginlib/class_list_macros.hpp>

namespace camaro_nav
{

AckermannRecovery::AckermannRecovery()
: nav2_behaviors::TimedBehavior<BackUpAction>()
{}

// ─────────────────────────────────────────────────────────────
// onConfigure: lê parâmetros e cria pub/sub
// ─────────────────────────────────────────────────────────────
void AckermannRecovery::onConfigure()
{
  auto node = node_.lock();
  if (!node) {
    throw std::runtime_error("AckermannRecovery: node expirou em onConfigure");
  }

  // Declara parâmetros com defaults do Camaro
  node->declare_parameter(behavior_name_ + ".wheelbase",           0.71);
  node->declare_parameter(behavior_name_ + ".max_steering_angle",  0.6);
  node->declare_parameter(behavior_name_ + ".robot_half_width",    0.23);
  node->declare_parameter(behavior_name_ + ".robot_half_length",   0.30);
  node->declare_parameter(behavior_name_ + ".backup_speed",        0.12);
  node->declare_parameter(behavior_name_ + ".min_clearance_rear",  0.20);
  node->declare_parameter(behavior_name_ + ".min_clearance_side",  0.15);
  node->declare_parameter(behavior_name_ + ".three_point_speed",   0.08);
  node->declare_parameter(behavior_name_ + ".max_maneuver_time",   30.0);
  node->declare_parameter(behavior_name_ + ".scan_topic",          std::string("scan_filtered"));
  node->declare_parameter(behavior_name_ + ".cmd_vel_topic",       std::string("cmd_vel_nav"));
  node->declare_parameter(behavior_name_ + ".body_frame_zones",    true);
  node->declare_parameter(behavior_name_ + ".lidar_x_offset",      0.55);
  node->declare_parameter(behavior_name_ + ".body_half_length_front", 0.60);
  node->declare_parameter(behavior_name_ + ".body_half_length_rear",  0.60);
  node->declare_parameter(behavior_name_ + ".body_half_width",     0.33);

  wheelbase_          = node->get_parameter(behavior_name_ + ".wheelbase").as_double();
  max_steering_angle_ = node->get_parameter(behavior_name_ + ".max_steering_angle").as_double();
  robot_half_width_   = node->get_parameter(behavior_name_ + ".robot_half_width").as_double();
  robot_half_length_  = node->get_parameter(behavior_name_ + ".robot_half_length").as_double();
  backup_speed_       = node->get_parameter(behavior_name_ + ".backup_speed").as_double();
  min_clearance_rear_ = node->get_parameter(behavior_name_ + ".min_clearance_rear").as_double();
  min_clearance_side_ = node->get_parameter(behavior_name_ + ".min_clearance_side").as_double();
  three_point_speed_  = node->get_parameter(behavior_name_ + ".three_point_speed").as_double();
  max_maneuver_time_  = node->get_parameter(behavior_name_ + ".max_maneuver_time").as_double();
  scan_topic_         = node->get_parameter(behavior_name_ + ".scan_topic").as_string();
  cmd_vel_topic_      = node->get_parameter(behavior_name_ + ".cmd_vel_topic").as_string();
  body_frame_zones_   = node->get_parameter(behavior_name_ + ".body_frame_zones").as_bool();
  lidar_x_offset_     = node->get_parameter(behavior_name_ + ".lidar_x_offset").as_double();
  body_half_length_front_ = node->get_parameter(behavior_name_ + ".body_half_length_front").as_double();
  body_half_length_rear_  = node->get_parameter(behavior_name_ + ".body_half_length_rear").as_double();
  body_half_width_    = node->get_parameter(behavior_name_ + ".body_half_width").as_double();

  // Raio mínimo de curvatura real do Camaro
  min_turning_radius_ = wheelbase_ / std::tan(max_steering_angle_);

  RCLCPP_INFO(node->get_logger(),
    "AckermannRecovery configurado: wheelbase=%.2f raio_min=%.2f m",
    wheelbase_, min_turning_radius_);

  // Publisher cmd_vel
  cmd_vel_pub_ = node->create_publisher<geometry_msgs::msg::Twist>(
    cmd_vel_topic_, rclcpp::SystemDefaultsQoS());

  // Subscriber scan
  scan_sub_ = node->create_subscription<sensor_msgs::msg::LaserScan>(
    scan_topic_, rclcpp::SensorDataQoS(),
    std::bind(&AckermannRecovery::scanCallback, this, std::placeholders::_1));
}

void AckermannRecovery::onCleanup()
{
  cmd_vel_pub_.reset();
  scan_sub_.reset();
  latest_scan_.reset();
}

// ─────────────────────────────────────────────────────────────
// onRun: chamado quando o Nav2 aciona o recovery
// ─────────────────────────────────────────────────────────────
nav2_behaviors::ResultStatus AckermannRecovery::onRun(
  const std::shared_ptr<const BackUpGoal> /*goal*/)
{
  if (!latest_scan_) {
    RCLCPP_WARN(logger_, "AckermannRecovery: sem dados do LIDAR ainda");
    return nav2_behaviors::ResultStatus{nav2_behaviors::Status::FAILED};
  }

  // Analisa o scan atual
  auto zones = analyzeScan(*latest_scan_);

  RCLCPP_INFO(logger_,
    "Zonas LIDAR — frente: %.2f  trás: %.2f  esq: %.2f  dir: %.2f",
    zones.front_min, zones.rear_min, zones.left_min, zones.right_min);

  // Decide qual manobra executar
  current_maneuver_ = decideManuever(zones);

  if (current_maneuver_ == ManeuverType::IMPOSSIBLE) {
    RCLCPP_ERROR(logger_, "AckermannRecovery: sem espaço para manobra!");
    return nav2_behaviors::ResultStatus{nav2_behaviors::Status::FAILED};
  }

  // Calcula distância segura de ré
  safe_backup_dist_ = computeSafeBackupDistance(zones);

  // Decide lado do esterço pelo maior espaço lateral
  steer_direction_ = (zones.left_min >= zones.right_min) ? 1 : -1;

  // Reinicia estado
  traveled_dist_      = 0.0;
  resetStep();
  cycle_ = 0;
  { bool ok = false; start_yaw_ = currentYaw(ok); }
  arc_dist_ = std::clamp(0.7 * (zones.rear_min - min_clearance_rear_), 0.0, 0.60);
  three_point_step_   = ThreePointStep::REVERSE_WITH_STEER;
  maneuver_start_time_ = node_.lock()->now();

  RCLCPP_INFO(logger_,
    "Manobra: %s | dist_ré: %.2f m | esterço: %s",
    current_maneuver_ == ManeuverType::SIMPLE_BACKUP ? "RÉ SIMPLES" : "3 PONTOS",
    safe_backup_dist_,
    steer_direction_ > 0 ? "ESQUERDA" : "DIREITA");

  // Nav2 (Jazzy) TimedBehavior: onRun deve retornar SUCCEEDED para que o
  // ciclo onCycleUpdate seja executado; RUNNING aqui aborta a acao.
  return nav2_behaviors::ResultStatus{nav2_behaviors::Status::SUCCEEDED};
}

// ─────────────────────────────────────────────────────────────
// onCycleUpdate: executado a cada ciclo do behavior_server
// ─────────────────────────────────────────────────────────────
nav2_behaviors::ResultStatus AckermannRecovery::onCycleUpdate()
{
  auto node = node_.lock();

  // Verifica timeout geral
  double elapsed = (node->now() - maneuver_start_time_).seconds();
  if (elapsed > max_maneuver_time_) {
    RCLCPP_WARN(logger_, "AckermannRecovery: timeout após %.1f s", elapsed);
    stopRobot();
    return nav2_behaviors::ResultStatus{nav2_behaviors::Status::FAILED};
  }

  switch (current_maneuver_) {
    case ManeuverType::SIMPLE_BACKUP:
      return executeSimpleBackup();
    case ManeuverType::THREE_POINT:
      return executeThreePoint();
    default:
      return nav2_behaviors::ResultStatus{nav2_behaviors::Status::FAILED};
  }
}

// ─────────────────────────────────────────────────────────────
// executeSimpleBackup: ré reta com distância calculada
// ─────────────────────────────────────────────────────────────
nav2_behaviors::ResultStatus AckermannRecovery::executeSimpleBackup()
{
  if (!latest_scan_) {
    stopRobot();
    return nav2_behaviors::ResultStatus{nav2_behaviors::Status::FAILED};
  }

  auto zones = analyzeScan(*latest_scan_);

  // Para se detectar obstáculo atrás muito perto
  if (zones.rear_min < min_clearance_rear_) {
    RCLCPP_INFO(logger_, "Ré simples: parou por obstáculo traseiro (%.2f m)", zones.rear_min);
    stopRobot();
    return nav2_behaviors::ResultStatus{nav2_behaviors::Status::SUCCEEDED};
  }

  // Para se atingiu a distância planejada
  if (traveled_dist_ >= safe_backup_dist_) {
    stopRobot();
    return nav2_behaviors::ResultStatus{nav2_behaviors::Status::SUCCEEDED};
  }

  // Publica ré reta
  publishCmdVel(-backup_speed_, 0.0);

  // Estimativa de distância percorrida por integração temporal
  // (ciclo do behavior_server ~ 0.1s com cycle_frequency=10Hz)
  traveled_dist_ = stepDistance(backup_speed_ * 0.1);

  return nav2_behaviors::ResultStatus{nav2_behaviors::Status::RUNNING};
}

// ─────────────────────────────────────────────────────────────
// executeThreePoint: manobra de 3 pontos Ackermann
//
// Passo 1: Ré com esterço máximo no lado com mais espaço
// Passo 2: Avança com esterço oposto (abre o ângulo)
// Passo 3: Ré reta curta para centralizar
// ─────────────────────────────────────────────────────────────
nav2_behaviors::ResultStatus AckermannRecovery::executeThreePoint()
{
  // v2.1: manobra de N pontos. Arcos de re e de frente com esterco maximo,
  // ambos girando o rumo para o mesmo lado (omega com o mesmo sinal), cada
  // arco limitado pela folga medida a partir do casco; repete ate atingir a
  // mudanca de rumo alvo ou max_cycles.
  if (!latest_scan_) {
    stopRobot();
    return nav2_behaviors::ResultStatus{nav2_behaviors::Status::FAILED};
  }
  auto zones = analyzeScan(*latest_scan_);
  const double angular_max = three_point_speed_ / min_turning_radius_;
  bool ok = false;
  const double yaw = currentYaw(ok);
  const double dyaw = ok ? std::abs(std::atan2(std::sin(yaw - start_yaw_), std::cos(yaw - start_yaw_))) : 0.0;

  switch (three_point_step_)
  {
    case ThreePointStep::REVERSE_WITH_STEER:
    {
      if (zones.rear_min < min_clearance_rear_ || traveled_dist_ >= arc_dist_ || arcStalled()) {
        stopRobot();
        three_point_step_ = ThreePointStep::FORWARD_WITH_STEER;
        arc_dist_ = std::clamp(0.7 * (zones.front_min - min_clearance_rear_), 0.0, 0.60);
        traveled_dist_ = 0.0; resetStep();
        return nav2_behaviors::ResultStatus{nav2_behaviors::Status::RUNNING};
      }
      publishCmdVel(-three_point_speed_, steer_direction_ * angular_max);
      traveled_dist_ = stepDistance(three_point_speed_ * 0.1);
      return nav2_behaviors::ResultStatus{nav2_behaviors::Status::RUNNING};
    }
    case ThreePointStep::FORWARD_WITH_STEER:
    {
      if (zones.front_min < min_clearance_rear_ || traveled_dist_ >= arc_dist_ || arcStalled()) {
        stopRobot();
        ++cycle_;
        if (dyaw >= target_heading_change_ || cycle_ >= max_cycles_) {
          three_point_step_ = ThreePointStep::DONE;
        } else {
          three_point_step_ = ThreePointStep::REVERSE_WITH_STEER;
          arc_dist_ = std::clamp(0.7 * (zones.rear_min - min_clearance_rear_), 0.0, 0.60);
        }
        traveled_dist_ = 0.0; resetStep();
        return nav2_behaviors::ResultStatus{nav2_behaviors::Status::RUNNING};
      }
      publishCmdVel(three_point_speed_, steer_direction_ * angular_max);
      traveled_dist_ = stepDistance(three_point_speed_ * 0.1);
      return nav2_behaviors::ResultStatus{nav2_behaviors::Status::RUNNING};
    }
    case ThreePointStep::DONE:
      RCLCPP_INFO(logger_, "Manobra de N pontos concluida: %d ciclos, giro %.2f rad", cycle_, dyaw);
      return nav2_behaviors::ResultStatus{
        dyaw > 0.05 ? nav2_behaviors::Status::SUCCEEDED : nav2_behaviors::Status::FAILED};
    default:
      return nav2_behaviors::ResultStatus{nav2_behaviors::Status::FAILED};
  }
}

// v2.1: arco travado (sem avancar) por mais que 3x o tempo nominal + 2 s
bool AckermannRecovery::arcStalled()
{
  auto n = node_.lock();
  if (!n) return false;
  const double nominal = arc_dist_ / std::max(three_point_speed_, 1e-3);
  return (n->now().seconds() - step_t0_) > 3.0 * nominal + 2.0;
}

double AckermannRecovery::currentYaw(bool & ok)
{
  geometry_msgs::msg::PoseStamped p;
  ok = nav2_util::getCurrentPose(p, *tf_, local_frame_, robot_base_frame_, transform_tolerance_);
  if (!ok) return 0.0;
  const auto & q = p.pose.orientation;
  return std::atan2(2.0 * (q.w * q.z + q.x * q.y), 1.0 - 2.0 * (q.y * q.y + q.z * q.z));
}

// ─────────────────────────────────────────────────────────────
// analyzeScan: divide o LIDAR em 4 zonas e retorna distância mín
// ─────────────────────────────────────────────────────────────
AckermannRecovery::ScanZones AckermannRecovery::analyzeScan(
  const sensor_msgs::msg::LaserScan & scan)
{
  ScanZones zones{10.0, 10.0, 10.0, 10.0};

  int num_ranges = static_cast<int>(scan.ranges.size());
  if (num_ranges == 0) return zones;

  float angle = scan.angle_min;
  float step  = scan.angle_increment;

  if (body_frame_zones_) {
    // v2: projeta cada ponto no base_link e mede a folga ate o CASCO do robo
    // (o LiDAR fica na frente do carro; medir "atras" a partir dele
    //  superestimaria a folga traseira em ~comprimento do robo).
    const double hw = body_half_width_ + min_clearance_side_;
    for (int i = 0; i < num_ranges; ++i, angle += step) {
      float r = scan.ranges[i];
      if (!std::isfinite(r) || r < scan.range_min || r > scan.range_max) continue;
      double x = lidar_x_offset_ + r * std::cos(angle);
      double y = r * std::sin(angle);
      if (std::abs(y) <= hw) {
        if (x > 0.0) zones.front_min = std::min(zones.front_min, x - body_half_length_front_);
        else         zones.rear_min  = std::min(zones.rear_min, -x - body_half_length_rear_);
      }
      if (x <= body_half_length_front_ && x >= -body_half_length_rear_) {
        if (y > 0.0) zones.left_min  = std::min(zones.left_min,  y - body_half_width_);
        else         zones.right_min = std::min(zones.right_min, -y - body_half_width_);
      }
    }
    for (double * z : {&zones.front_min, &zones.rear_min, &zones.left_min, &zones.right_min}) {
      *z = std::max(*z, 0.0);
    }
    return zones;
  }

  for (int i = 0; i < num_ranges; ++i, angle += step) {
    float r = scan.ranges[i];
    if (!std::isfinite(r) || r < scan.range_min || r > scan.range_max) {
      continue;
    }

    double deg = std::fmod(angle * 180.0 / M_PI + 360.0, 360.0);

    // Frente: 0° ± 40°  ou  320°–360°
    if (deg <= 40.0 || deg >= 320.0) {
      zones.front_min = std::min(zones.front_min, static_cast<double>(r));
    }
    // Esquerda: 50°–130°
    else if (deg >= 50.0 && deg <= 130.0) {
      zones.left_min = std::min(zones.left_min, static_cast<double>(r));
    }
    // Trás: 140°–220°
    else if (deg >= 140.0 && deg <= 220.0) {
      zones.rear_min = std::min(zones.rear_min, static_cast<double>(r));
    }
    // Direita: 230°–310°
    else if (deg >= 230.0 && deg <= 310.0) {
      zones.right_min = std::min(zones.right_min, static_cast<double>(r));
    }
  }

  return zones;
}

// ─────────────────────────────────────────────────────────────
// decideManuever: escolhe a estratégia baseado nas zonas
// ─────────────────────────────────────────────────────────────
AckermannRecovery::ManeuverType AckermannRecovery::decideManuever(
  const ScanZones & zones)
{
  const double available_rear  = zones.rear_min - min_clearance_rear_;
  const double available_front = zones.front_min - min_clearance_rear_;
  double corridor_width = zones.left_min + zones.right_min;
  if (body_frame_zones_) {
    corridor_width = zones.left_min + zones.right_min + 2.0 * body_half_width_;
  }
  const bool corridor_fits_turn =
    corridor_width >= (min_turning_radius_ * 2.0 + robot_half_width_ * 2.0);
  // re reta so quando ha espaco atras e o corredor comporta a curva depois
  if (available_rear >= 0.25 && corridor_fits_turn) {
    return ManeuverType::SIMPLE_BACKUP;
  }
  // manobra de N pontos se houver ao menos 5 cm uteis em algum sentido
  if (std::max(available_rear, available_front) >= 0.05) {
    return ManeuverType::THREE_POINT;
  }
  return ManeuverType::IMPOSSIBLE;
}

// ─────────────────────────────────────────────────────────────
// computeSafeBackupDistance: calcula distância de ré com margem
// ─────────────────────────────────────────────────────────────
double AckermannRecovery::computeSafeBackupDistance(const ScanZones & zones)
{
  double available = zones.rear_min - min_clearance_rear_;
  // Usa 70% do espaço disponível como margem de segurança
  double safe = available * 0.70;
  // Limita entre 0.10m e 0.60m
  return std::clamp(safe, 0.10, 0.60);
}

// ─────────────────────────────────────────────────────────────
// Helpers
// ─────────────────────────────────────────────────────────────
// v2: distancia percorrida no passo atual, medida pelo TF (odom -> base)
void AckermannRecovery::resetStep()
{
  if (auto n = node_.lock()) { step_t0_ = n->now().seconds(); }
  have_step_start_ = nav2_util::getCurrentPose(
    step_start_, *tf_, local_frame_, robot_base_frame_, transform_tolerance_);
}

double AckermannRecovery::stepDistance(double fallback_increment)
{
  geometry_msgs::msg::PoseStamped now;
  if (have_step_start_ && nav2_util::getCurrentPose(
      now, *tf_, local_frame_, robot_base_frame_, transform_tolerance_))
  {
    return std::hypot(now.pose.position.x - step_start_.pose.position.x,
                      now.pose.position.y - step_start_.pose.position.y);
  }
  return traveled_dist_ + fallback_increment;
}

void AckermannRecovery::scanCallback(
  const sensor_msgs::msg::LaserScan::SharedPtr msg)
{
  latest_scan_ = msg;
}

void AckermannRecovery::publishCmdVel(double linear_x, double angular_z)
{
  geometry_msgs::msg::Twist cmd;
  cmd.linear.x  = linear_x;
  cmd.angular.z = angular_z;
  cmd_vel_pub_->publish(cmd);
}

void AckermannRecovery::stopRobot()
{
  publishCmdVel(0.0, 0.0);
}

}  // namespace camaro_nav

// ── Registro do plugin pro pluginlib ──
PLUGINLIB_EXPORT_CLASS(camaro_nav::AckermannRecovery, nav2_core::Behavior)