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
    
    cur.execute("SELECT COALESCE(MAX(trs_log_index), 0) FROM remote.teleop_response_log")
    max_trs_idx = cur.fetchone()[0]
    
    cur.execute("SELECT COALESCE(MAX(tpr_log_index), 0) FROM remote.teleoppopup_request_log")
    max_tpr_idx = cur.fetchone()[0]
    
    print(f"Max Response Index (trs_log_index): {max_trs_idx}")
    print(f"Max Popup Index (tpr_log_index): {max_tpr_idx}")
        
    cur.close()
    conn.close()
except Exception as e:
    print(f"Error: {e}")
