#include "camaro_description/ackermann_recovery.hpp"
#include <pluginlib/class_list_macros.hpp>
#include <nav2_util/node_utils.hpp>
#include <nav2_util/robot_utils.hpp>
#include <nav2_costmap_2d/cost_values.hpp>

namespace camaro_nav
{

namespace
{
constexpr double kSimStep = 0.05;  // passo da simulação de colisão (m)
}

AckermannRecovery::AckermannRecovery()
: nav2_behaviors::TimedBehavior<BackUpAction>()
{}

// ─────────────────────────────────────────────────────────────
// onConfigure: lê parâmetros
// ─────────────────────────────────────────────────────────────
void AckermannRecovery::onConfigure()
{
  auto node = node_.lock();
  if (!node) {
    throw std::runtime_error("AckermannRecovery: node expirou em onConfigure");
  }

  const std::string p = behavior_name_ + ".";
  nav2_util::declare_parameter_if_not_declared(node, p + "wheelbase", rclcpp::ParameterValue(0.71));
  nav2_util::declare_parameter_if_not_declared(node, p + "max_steering_angle", rclcpp::ParameterValue(0.6));
  nav2_util::declare_parameter_if_not_declared(node, p + "steering_usage", rclcpp::ParameterValue(0.9));
  nav2_util::declare_parameter_if_not_declared(node, p + "backup_speed", rclcpp::ParameterValue(0.12));
  nav2_util::declare_parameter_if_not_declared(node, p + "max_speed", rclcpp::ParameterValue(0.20));
  nav2_util::declare_parameter_if_not_declared(node, p + "min_useful_dist", rclcpp::ParameterValue(0.15));
  nav2_util::declare_parameter_if_not_declared(node, p + "simulate_ahead_time", rclcpp::ParameterValue(1.5));
  nav2_util::declare_parameter_if_not_declared(node, p + "max_maneuver_time", rclcpp::ParameterValue(30.0));

  wheelbase_           = node->get_parameter(p + "wheelbase").as_double();
  max_steering_angle_  = node->get_parameter(p + "max_steering_angle").as_double();
  steering_usage_      = node->get_parameter(p + "steering_usage").as_double();
  backup_speed_        = node->get_parameter(p + "backup_speed").as_double();
  max_speed_           = node->get_parameter(p + "max_speed").as_double();
  min_useful_dist_     = node->get_parameter(p + "min_useful_dist").as_double();
  simulate_ahead_time_ = node->get_parameter(p + "simulate_ahead_time").as_double();
  max_maneuver_time_   = node->get_parameter(p + "max_maneuver_time").as_double();

  // Curvatura máxima usada na manobra (1/R), com folga no esterço
  max_curvature_ = std::tan(max_steering_angle_ * steering_usage_) / wheelbase_;

  RCLCPP_INFO(logger_,
    "AckermannRecovery configurado: wheelbase=%.2f raio_manobra=%.2f m",
    wheelbase_, 1.0 / max_curvature_);
}

// ─────────────────────────────────────────────────────────────
// onRun: planeja a manobra no costmap local
// (precisa retornar SUCCEEDED para o TimedBehavior seguir para o loop)
// ─────────────────────────────────────────────────────────────
nav2_behaviors::ResultStatus AckermannRecovery::onRun(
  const std::shared_ptr<const BackUpGoal> goal)
{
  using nav2_behaviors::ResultStatus;
  using nav2_behaviors::Status;

  geometry_msgs::msg::Pose2D pose;
  if (!getPose2D(pose)) {
    RCLCPP_ERROR(logger_, "AckermannRecovery: sem TF %s -> %s",
      local_frame_.c_str(), robot_base_frame_.c_str());
    return ResultStatus{Status::FAILED, BackUpResult::TF_ERROR};
  }

  const double target = std::abs(goal->target.x) > 1e-3 ? std::abs(goal->target.x) : 0.5;
  speed_ = std::abs(goal->speed) > 1e-3 ? std::abs(goal->speed) : backup_speed_;
  speed_ = std::min(speed_, max_speed_);

  // ── Candidata 1: ré reta ──
  const double d_straight = freeDistance(pose, -1, 0.0, target);
  const double score_straight =
    d_straight - 0.5 * poseCost(propagate(pose, -1, 0.0, d_straight)) / 254.0;

  plan_.clear();
  double best_score = -1.0;

  if (d_straight >= 0.9 * target) {
    // Coube a distância pedida: ré reta é a manobra mais previsível
    plan_ = {{-1, 0.0, d_straight}};
    best_score = score_straight;
  } else {
    if (d_straight >= min_useful_dist_) {
      plan_ = {{-1, 0.0, d_straight}};
      best_score = score_straight;
    }
    // ── Candidatas 2 e 3: 3 pontos (ré esterçando + avanço com esterço oposto) ──
    for (int side : {1, -1}) {
      const double k = side * max_curvature_;
      const double d_rev = freeDistance(pose, -1, k, target);
      if (d_rev < min_useful_dist_) {
        continue;
      }
      const auto after_rev = propagate(pose, -1, k, d_rev);
      const double d_fwd = freeDistance(after_rev, +1, -k, d_rev);
      const auto end_pose = propagate(after_rev, +1, -k, d_fwd);
      // Avançar pouco não ajuda — só inclui o passo 2 se for útil
      const bool use_fwd = d_fwd >= min_useful_dist_;
      const double score = d_rev + (use_fwd ? 0.5 * d_fwd : 0.0) -
        0.5 * poseCost(use_fwd ? end_pose : after_rev) / 254.0;
      if (score > best_score) {
        best_score = score;
        plan_ = {{-1, k, d_rev}};
        if (use_fwd) {
          plan_.push_back({+1, -k, d_fwd});
        }
      }
    }
  }

  if (plan_.empty()) {
    RCLCPP_ERROR(logger_, "AckermannRecovery: sem espaço livre para manobrar");
    return ResultStatus{Status::FAILED, BackUpResult::COLLISION_AHEAD};
  }

  segment_idx_ = 0;
  segment_traveled_ = 0.0;
  total_traveled_ = 0.0;
  last_pose_ = pose;
  maneuver_start_time_ = clock_->now();

  for (size_t i = 0; i < plan_.size(); ++i) {
    RCLCPP_INFO(logger_, "Manobra passo %zu: %s %s %.2f m", i + 1,
      plan_[i].direction > 0 ? "FRENTE" : "RÉ",
      plan_[i].curvature > 0 ? "esq" : (plan_[i].curvature < 0 ? "dir" : "reto"),
      plan_[i].distance);
  }

  return ResultStatus{Status::SUCCEEDED, BackUpResult::NONE};
}

// ─────────────────────────────────────────────────────────────
// onCycleUpdate: executa o plano em malha fechada pela odometria
// ─────────────────────────────────────────────────────────────
nav2_behaviors::ResultStatus AckermannRecovery::onCycleUpdate()
{
  using nav2_behaviors::ResultStatus;
  using nav2_behaviors::Status;

  const double elapsed = (clock_->now() - maneuver_start_time_).seconds();
  if (elapsed > max_maneuver_time_) {
    RCLCPP_WARN(logger_, "AckermannRecovery: timeout após %.1f s", elapsed);
    stopRobot();
    return ResultStatus{Status::FAILED, BackUpResult::TIMEOUT};
  }

  geometry_msgs::msg::Pose2D pose;
  if (!getPose2D(pose)) {
    stopRobot();
    return ResultStatus{Status::FAILED, BackUpResult::TF_ERROR};
  }

  const double step = std::hypot(pose.x - last_pose_.x, pose.y - last_pose_.y);
  segment_traveled_ += step;
  total_traveled_ += step;
  last_pose_ = pose;

  auto feedback = std::make_shared<BackUpAction::Feedback>();
  feedback->distance_traveled = static_cast<float>(total_traveled_);
  action_server_->publish_feedback(feedback);

  const Segment & seg = plan_[segment_idx_];
  const double remaining = seg.distance - segment_traveled_;

  // Checa colisão no trecho logo à frente do movimento
  bool blocked = false;
  if (remaining > 0.0) {
    const double horizon = std::min(remaining, speed_ * simulate_ahead_time_);
    blocked = freeDistance(pose, seg.direction, seg.curvature, horizon) + 1e-3 < horizon;
  }

  if (remaining <= 0.0 || blocked) {
    if (blocked) {
      RCLCPP_INFO(logger_, "Passo %zu interrompido: obstáculo no costmap", segment_idx_ + 1);
    }
    stopRobot();
    ++segment_idx_;
    segment_traveled_ = 0.0;
    if (segment_idx_ >= plan_.size()) {
      if (total_traveled_ >= min_useful_dist_) {
        RCLCPP_INFO(logger_, "Manobra concluída (%.2f m)", total_traveled_);
        return ResultStatus{Status::SUCCEEDED, BackUpResult::NONE};
      }
      return ResultStatus{Status::FAILED, BackUpResult::COLLISION_AHEAD};
    }
    return ResultStatus{Status::RUNNING, BackUpResult::NONE};
  }

  publishCmd(seg.direction, seg.curvature);
  return ResultStatus{Status::RUNNING, BackUpResult::NONE};
}

// ─────────────────────────────────────────────────────────────
// Helpers
// ─────────────────────────────────────────────────────────────
bool AckermannRecovery::getPose2D(geometry_msgs::msg::Pose2D & pose)
{
  geometry_msgs::msg::PoseStamped current;
  if (!nav2_util::getCurrentPose(
      current, *tf_, local_frame_, robot_base_frame_, transform_tolerance_))
  {
    return false;
  }
  pose.x = current.pose.position.x;
  pose.y = current.pose.position.y;
  pose.theta = tf2::getYaw(current.pose.orientation);
  return true;
}

geometry_msgs::msg::Pose2D AckermannRecovery::propagate(
  const geometry_msgs::msg::Pose2D & start, int direction,
  double curvature, double distance)
{
  // Integração em passos curtos (modelo bicicleta, referência no base_link)
  geometry_msgs::msg::Pose2D p = start;
  double done = 0.0;
  while (done < distance) {
    const double ds = std::min(kSimStep, distance - done) * direction;
    p.x += ds * std::cos(p.theta);
    p.y += ds * std::sin(p.theta);
    p.theta += ds * curvature;
    done += std::abs(ds);
  }
  return p;
}

double AckermannRecovery::freeDistance(
  const geometry_msgs::msg::Pose2D & start, int direction,
  double curvature, double max_dist)
{
  geometry_msgs::msg::Pose2D p = start;
  double done = 0.0;
  bool fetch = true;
  while (done < max_dist) {
    const double step = std::min(kSimStep, max_dist - done);
    const auto next = propagate(p, direction, curvature, step);
    if (!local_collision_checker_->isCollisionFree(next, fetch)) {
      break;
    }
    fetch = false;
    p = next;
    done += step;
  }
  return done;
}

double AckermannRecovery::poseCost(const geometry_msgs::msg::Pose2D & pose)
{
  try {
    return local_collision_checker_->scorePose(pose, false);
  } catch (const std::exception &) {
    return static_cast<double>(nav2_costmap_2d::NO_INFORMATION);
  }
}

void AckermannRecovery::publishCmd(int direction, double curvature)
{
  // Ackermann: yaw_rate = v * curvatura (o plugin do Gazebo converte em esterço)
  auto cmd = std::make_unique<geometry_msgs::msg::TwistStamped>();
  cmd->header.frame_id = robot_base_frame_;
  cmd->header.stamp = clock_->now();
  cmd->twist.linear.x = direction * speed_;
  cmd->twist.angular.z = direction * speed_ * curvature;
  vel_pub_->publish(std::move(cmd));
}

}  // namespace camaro_nav

// ── Registro do plugin pro pluginlib ──
PLUGINLIB_EXPORT_CLASS(camaro_nav::AckermannRecovery, nav2_core::Behavior)
