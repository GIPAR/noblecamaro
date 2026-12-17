import os
from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument, IncludeLaunchDescription, TimerAction
from launch.conditions import IfCondition, UnlessCondition
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution
from launch_ros.actions import Node

def generate_launch_description():
    pkg = get_package_share_directory('camaro_description')

    params_arg = DeclareLaunchArgument(
        'params_file',
        default_value='nav2_params_light.yaml',
        description='Config do Nav2 por perfil: nav2_params_light.yaml ou nav2_params_high.yaml'
    )
    # Mapa salvo (ignorado com slam:=true). Aceita caminho absoluto.
    map_arg = DeclareLaunchArgument(
        'map',
        default_value=os.path.join(pkg, 'maps', 'corridor_rooms.yaml'),
        description='YAML do mapa usado pelo map_server + AMCL'
    )
    # slam:=true -> SLAM Toolbox mapeia em tempo real (substitui map_server + AMCL)
    slam_arg = DeclareLaunchArgument(
        'slam', default_value='false',
        description='true = mapear com SLAM Toolbox; false = AMCL sobre mapa salvo'
    )
    rviz_arg = DeclareLaunchArgument(
        'rviz', default_value='true', description='Abrir o RViz2'
    )
    # O footprint dinâmico muda o polígono do costmap LOCAL conforme o esterço.
    # Desligado por padrão: o MPPI já simula a área varrida em cada trajetória
    # e cada mudança de footprint força o costmap a recalcular a inflação.
    dyn_fp_arg = DeclareLaunchArgument(
        'dynamic_footprint', default_value='false',
        description='true = footprint do costmap local acompanha o esterço'
    )

    nav2_params   = PathJoinSubstitution([pkg, 'config', LaunchConfiguration('params_file')])
    filter_params = os.path.join(pkg, 'config', 'laser_filter.yaml')
    slam_params   = os.path.join(pkg, 'config', 'slam_params.yaml')
    map_file      = LaunchConfiguration('map')
    use_slam      = LaunchConfiguration('slam')

    params = [nav2_params, {'use_sim_time': True}]

    # =========================================================
    # LASER FILTER
    # =========================================================
    laser_filter = Node(
        package='laser_filters',
        executable='scan_to_scan_filter_chain',
        name='scan_to_scan_filter_chain',
        output='screen',
        parameters=[filter_params, {'use_sim_time': True}],
        remappings=[
            ('scan', '/scan'),
            ('scan_filtered', '/scan_filtered'),
        ]
    )

    # =========================================================
    # MAP SERVER — carrega o mapa salvo
    # =========================================================
    map_server = Node(
        package='nav2_map_server',
        executable='map_server',
        name='map_server',
        output='screen',
        parameters=[{'use_sim_time': True, 'yaml_filename': map_file}],
        condition=UnlessCondition(use_slam)
    )

    # =========================================================
    # AMCL — localiza o robô dentro do mapa (publica map -> odom)
    # =========================================================
    amcl = Node(
        package='nav2_amcl',
        executable='amcl',
        name='amcl',
        output='screen',
        parameters=params,
        condition=UnlessCondition(use_slam)
    )

    # =========================================================
    # LIFECYCLE MANAGER — ativa map_server + amcl
    # =========================================================
    lifecycle_manager_localization = Node(
        package='nav2_lifecycle_manager',
        executable='lifecycle_manager',
        name='lifecycle_manager_localization',
        output='screen',
        parameters=[{
            'use_sim_time': True,
            'autostart': True,
            'node_names': ['map_server', 'amcl']
        }],
        condition=UnlessCondition(use_slam)
    )

    # =========================================================
    # SLAM TOOLBOX (slam:=true) — publica /map e map -> odom
    # Salvar o mapa depois:
    #   ros2 run nav2_map_server map_saver_cli -f ~/meu_mapa
    # =========================================================
    slam = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(os.path.join(
            get_package_share_directory('slam_toolbox'), 'launch', 'online_async_launch.py')),
        launch_arguments={
            'slam_params_file': slam_params,
            'use_sim_time': 'true',
        }.items(),
        condition=IfCondition(use_slam)
    )

    # =========================================================
    # NAV2 — nós de navegação (iguais aos que já tinha)
    # =========================================================
    controller_server = Node(package='nav2_controller', executable='controller_server',
                              output='screen', parameters=params,
                              remappings=[('cmd_vel', 'cmd_vel_nav')])
    smoother_server = Node(package='nav2_smoother', executable='smoother_server',
                            output='screen', parameters=params)
    planner_server = Node(package='nav2_planner', executable='planner_server',
                           output='screen', parameters=params)
    behavior_server = Node(package='nav2_behaviors', executable='behavior_server',
                            output='screen', parameters=params,
                            remappings=[('cmd_vel', 'cmd_vel_nav')])
    bt_navigator = Node(package='nav2_bt_navigator', executable='bt_navigator',
                         output='screen', parameters=params + [{
                             'default_nav_to_pose_bt_xml': os.path.join(pkg, 'behavior_trees', 'camaro_nav.xml')
                         }])
    waypoint_follower = Node(package='nav2_waypoint_follower', executable='waypoint_follower',
                              output='screen', parameters=params)
    collision_monitor = Node(package='nav2_collision_monitor', executable='collision_monitor',
                              output='screen', parameters=params)

    # =========================================================
    # DYNAMIC FOOTPRINT (dynamic_footprint:=true) — recalcula o footprint
    # a partir do esterço (/joint_states) e publica só no costmap LOCAL.
    # O global fica com o footprint fixo do YAML: o Smac Hybrid planeja
    # mal com um footprint que muda no meio do plano.
    # =========================================================
    dynamic_footprint = Node(
        package='camaro_description',
        executable='dynamic_footprint_node',
        name='dynamic_footprint_node',
        output='screen',
        parameters=[{
            'use_sim_time': True,
            'wheelbase': 0.71,
            'half_width': 0.33,
            'half_length_front': 0.60,
            'half_length_rear': 0.60,
            'rear_axle_offset': 0.335,
            'safety_margin': 0.02,
            'max_steering_angle': 0.6,
            'publish_rate_hz': 10.0,
            'local_footprint_topic': '/local_costmap/footprint',
            'global_footprint_topic': '',
        }],
        condition=IfCondition(LaunchConfiguration('dynamic_footprint'))
    )

    lifecycle_manager_navigation = Node(
        package='nav2_lifecycle_manager',
        executable='lifecycle_manager',
        name='lifecycle_manager_navigation',
        output='screen',
        parameters=[{
            'use_sim_time': True,
            'autostart': True,
            'node_names': [
                'controller_server', 'smoother_server', 'planner_server',
                'behavior_server', 'bt_navigator', 'waypoint_follower',
                'collision_monitor',
            ]
        }]
    )

    rviz = Node(
        package='rviz2',
        executable='rviz2',
        name='rviz2',
        output='screen',
        parameters=[{'use_sim_time': True}],
        arguments=['-d', os.path.join(pkg, 'config', 'nav2.rviz')],
        condition=IfCondition(LaunchConfiguration('rviz'))
    )

    # localização sobe primeiro, navegação 3s depois
    localization_nodes = [map_server, amcl, lifecycle_manager_localization, slam]
    nav2_nodes = TimerAction(
        period=3.0,
        actions=[
            controller_server, smoother_server, planner_server, behavior_server,
            bt_navigator, waypoint_follower, collision_monitor, dynamic_footprint,
            lifecycle_manager_navigation,
        ]
    )

    return LaunchDescription([
        params_arg,
        map_arg,
        slam_arg,
        rviz_arg,
        dyn_fp_arg,
        laser_filter,
        *localization_nodes,
        nav2_nodes,
        rviz,
    ])