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
    
    print("--- Searching for Service Info related tables ---")
    cur.execute("""
        SELECT table_schema, table_name 
        FROM information_schema.tables 
        WHERE table_schema = 'remote' AND table_name LIKE '%service_info%';
    """)
    for row in cur.fetchall():
        print(f"Table: {row[0]}.{row[1]}")
        
    cur.close()
    conn.close()
except Exception as e:
    print(f"Error: {e}")
