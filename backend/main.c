#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <mysql/mysql.h>

// Database configuration
#define DB_HOST "localhost"
#define DB_USER "root"        // Change to your MySQL user
#define DB_PASS "password"    // Change to your MySQL password
#define DB_NAME "todo_db"

// Helper function to decode URL-encoded POST data
void urldecode(char *dst, const char *src) {
    char a, b;
    while (*src) {
        if ((*src == '%') && ((a = src[1]) && (b = src[2])) && (isxdigit(a) && isxdigit(b))) {
            if (a >= 'a') a -= 'a'-'A';
            if (a >= 'A') a -= ('A' - 10);
            else a -= '0';
            if (b >= 'a') b -= 'a'-'A';
            if (b >= 'A') b -= ('A' - 10);
            else b -= '0';
            *dst++ = 16*a+b;
            src+=3;
        } else if (*src == '+') {
            *dst++ = ' ';
            src++;
        } else {
            *dst++ = *src++;
        }
    }
    *dst++ = '\0';
}

// Helper function to escape JSON strings
void json_escape(char *dst, const char *src) {
    while (*src) {
        if (*src == '"' || *src == '\\') {
            *dst++ = '\\';
        }
        *dst++ = *src++;
    }
    *dst++ = '\0';
}

int main() {
    // CGI requirement: output HTTP headers first
    printf("Content-Type: application/json\n\n");

    MYSQL *conn = mysql_init(NULL);
    if (conn == NULL) {
        printf("{\"error\": \"MySQL initialization failed\"}\n");
        return 1;
    }

    if (mysql_real_connect(conn, DB_HOST, DB_USER, DB_PASS, DB_NAME, 0, NULL, 0) == NULL) {
        printf("{\"error\": \"Database connection failed: %s\"}\n", mysql_error(conn));
        mysql_close(conn);
        return 1;
    }

    char *method = getenv("REQUEST_METHOD");
    if (method == NULL) method = "GET"; // Default for testing

    if (strcmp(method, "GET") == 0) {
        // Fetch all todos
        if (mysql_query(conn, "SELECT id, title, completed FROM todos ORDER BY created_at DESC")) {
            printf("{\"error\": \"Query failed\"}\n");
        } else {
            MYSQL_RES *result = mysql_store_result(conn);
            MYSQL_ROW row;
            printf("[");
            int first = 1;
            while ((row = mysql_fetch_row(result))) {
                if (!first) printf(",");
                
                char escaped_title[1024] = {0};
                json_escape(escaped_title, row[1]);
                
                printf("{\"id\": %s, \"title\": \"%s\", \"completed\": %s}", 
                       row[0], escaped_title, strcmp(row[2], "1") == 0 ? "true" : "false");
                first = 0;
            }
            printf("]\n");
            mysql_free_result(result);
        }
    } 
    else if (strcmp(method, "POST") == 0) {
        // Create new todo
        char *len_str = getenv("CONTENT_LENGTH");
        if (len_str) {
            int len = atoi(len_str);
            char *buf = malloc(len + 1);
            if (buf) {
                fread(buf, 1, len, stdin);
                buf[len] = '\0';

                // Look for "title="
                char *title_start = strstr(buf, "title=");
                if (title_start) {
                    title_start += 6;
                    char decoded_title[512] = {0};
                    urldecode(decoded_title, title_start);

                    // Escape for SQL insertion
                    char sql_title[1024];
                    mysql_real_escape_string(conn, sql_title, decoded_title, strlen(decoded_title));

                    char query[1200];
                    sprintf(query, "INSERT INTO todos (title) VALUES ('%s')", sql_title);
                    
                    if (mysql_query(conn, query)) {
                        printf("{\"error\": \"Insert failed\"}\n");
                    } else {
                        printf("{\"success\": true, \"id\": %llu}\n", mysql_insert_id(conn));
                    }
                } else {
                    printf("{\"error\": \"Missing title parameter\"}\n");
                }
                free(buf);
            }
        }
    }
    else if (strcmp(method, "PUT") == 0) {
        // Toggle completed status (expects query string ?id=1&completed=1)
        char *query_str = getenv("QUERY_STRING");
        int id = 0;
        int completed = 0;
        
        if (query_str) {
            sscanf(query_str, "id=%d&completed=%d", &id, &completed);
            if (id > 0) {
                char query[256];
                sprintf(query, "UPDATE todos SET completed = %d WHERE id = %d", completed, id);
                if (mysql_query(conn, query)) {
                    printf("{\"error\": \"Update failed\"}\n");
                } else {
                    printf("{\"success\": true}\n");
                }
            } else {
                 printf("{\"error\": \"Invalid ID\"}\n");
            }
        }
    }
    else if (strcmp(method, "DELETE") == 0) {
        // Delete todo (expects query string ?id=1)
        char *query_str = getenv("QUERY_STRING");
        int id = 0;
        
        if (query_str) {
            sscanf(query_str, "id=%d", &id);
            if (id > 0) {
                char query[256];
                sprintf(query, "DELETE FROM todos WHERE id = %d", id);
                if (mysql_query(conn, query)) {
                    printf("{\"error\": \"Delete failed\"}\n");
                } else {
                    printf("{\"success\": true}\n");
                }
            } else {
                printf("{\"error\": \"Invalid ID\"}\n");
            }
        }
    } else {
        printf("{\"error\": \"Method not supported\"}\n");
    }

    mysql_close(conn);
    return 0;
}