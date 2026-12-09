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
    
    print("--- Structure of remote.registration_request_log ---")
    cur.execute("""
        SELECT column_name, data_type, is_nullable
        FROM information_schema.columns
        WHERE table_schema = 'remote' AND table_name = 'registration_request_log'
        ORDER BY ordinal_position;
    """)
    for row in cur.fetchall():
        print(f"Column: {row[0]:<25} | Type: {row[1]:<15} | Nullable: {row[2]}")
        
    cur.close()
    conn.close()
except Exception as e:
    print(f"Error: {e}")
