uint8 vehicle_id
uint16 traffic_light_id
string status
# Signed stopline distance along vehicle heading [m]:
#   + ahead (approaching stop line), - behind (already passed stop line)
float32 last_distance
uint16 remaining_time
uint16 status_mask
int64 node_id
int32 dir_code
string turn_direction
float64 stop_utm_e
float64 stop_utm_n
# true when visual_node intersection lock is active (vehicle inside intersection hold)
bool intersection_holding
