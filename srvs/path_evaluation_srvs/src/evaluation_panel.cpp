#include "evaluation_panel.hpp"

namespace evaluation_panel
{

EvalRequest::EvalRequest(QWidget* parent)
    : rviz_common::Panel(parent)
{
    // Your panel setup goes here
}

EvalRequest::~EvalRequest() = default;

}  // namespace evaluation_panel

#include <pluginlib/class_list_macros.hpp>
PLUGINLIB_EXPORT_CLASS(evaluation_panel::EvalRequest, rviz_common::Panel)
