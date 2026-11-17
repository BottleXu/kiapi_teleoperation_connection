import psycopg2
import sys

try:
    conn = psycopg2.connect(
        host="127.0.0.1",
        port=5000,
        database="database_name",
        user="user_id",
        password="user_password"
    )
    cur = conn.cursor()
    
    print("--- Table Structure (remote.teleop_response_log) ---")
    cur.execute("""
        SELECT column_name, data_type, is_nullable
        FROM information_schema.columns
        WHERE table_schema = 'remote' AND table_name = 'teleop_response_log'
        ORDER BY ordinal_position;
    """)
    for row in cur.fetchall():
        print(f"Column: {row[0]:<20} | Type: {row[1]:<15} | Nullable: {row[2]}")
        
    print("\n--- Recent Data Samples (Last 5 rows) ---")
    cur.execute("SELECT * FROM remote.teleop_response_log ORDER BY trs_log_index DESC LIMIT 5;")
    colnames = [desc[0] for desc in cur.description]
    print(" | ".join(colnames))
    for row in cur.fetchall():
        print(" | ".join(map(str, row)))
        
    cur.close()
    conn.close()
except Exception as e:
    print(f"Error: {e}")
