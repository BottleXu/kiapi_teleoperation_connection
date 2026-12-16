#ifndef PATH_EVALUATION_SRVS__EVALUATION_PANEL_HPP_
#define PATH_EVALUATION_SRVS__EVALUATION_PANEL_HPP_

#include <rviz_common/panel.hpp>

namespace evaluation_panel{
    class EvalRequest : public rviz_common::Panel{
        Q_OBJECT
        public:
            explicit EvalRequest(QWidget * parent = 0);
            ~EvalRequest() override;
};
}  // namespace evaluation_panel

#endif  // PATH_EVALUATION_SRVS__EVALUATION_PANEL_HPP_