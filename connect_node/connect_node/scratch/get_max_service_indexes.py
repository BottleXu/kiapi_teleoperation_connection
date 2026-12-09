import psycopg2

try:
    conn = psycopg2.connect(
        host="127.0.0.1",
        port=5000,
        database="database_name",
        user="user_id",
        password="user_password"
    )
    cur = conn.cursor()
    
    cur.execute("SELECT COALESCE(MAX(st_log_index), 0) FROM remote.serviceinfo_transmit_log")
    max_log_idx = cur.fetchone()[0]
    
    cur.execute("SELECT COALESCE(MAX(st_way_index), 0) FROM remote.serviceinfo_transmit_waypoints")
    max_way_idx = cur.fetchone()[0]
    
    print(f"Max Log Index: {max_log_idx}")
    print(f"Max Waypoint Index: {max_way_idx}")
        
    cur.close()
    conn.close()
except Exception as e:
    print(f"Error: {e}")
