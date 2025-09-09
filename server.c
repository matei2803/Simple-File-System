#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <libgen.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <limits.h>
#include <dirent.h>
#include <sys/stat.h>
#include <stdbool.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#define MAX_CONNECTIONS 10

// Structură pentru a gestiona conexiunile
typedef struct {
    char file_path[PATH_MAX];
    int read_count; 
    bool is_writing;
    int active_connections;
    pthread_mutex_t lock;
    pthread_cond_t cond;
} ServerState;

ServerState server_state = {0, PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER};

pthread_mutex_t log_mutex = PTHREAD_MUTEX_INITIALIZER;
void log_operation(const char *operation, const char *file_path, const char *search_word);

void listFilesRecursively(char *basePath, char **fileList, int *currentSize, int *maxSize, int baseOffset);
void request_list(int sock);
void download_file(int sock);
void upload_file(int sock);
void delete_file(int sock);
void move_file(int sock);
void update_file(int sock);
void search_files(int sock);

void *client_handler(void *socket_desc) {
    int sock = *(int*)socket_desc;
    free(socket_desc);
    uint32_t operation_code;

    read(sock, &operation_code, sizeof(operation_code));
    operation_code = ntohl(operation_code);

    switch (operation_code) {
        case 0x0:  // LIST
            request_list(sock);
            break;
        case 0x1:  // DOWNLOAD
            download_file(sock);
            break;
        case 0x2:  // UPLOAD
            upload_file(sock);
            break;
        case 0x4:  // DELETE
            delete_file(sock);
            break;
        case 0x8:  // MOVE
            move_file(sock);
            break;
        case 0x10: // UPDATE
            update_file(sock);
            break;
        case 0x20: // SEARCH
            search_files(sock);
            break;
        default:
            uint32_t status = 0x10;
            status = htonl(status);
            send(sock, &status, sizeof(status), 0);
            break;
    }

    pthread_mutex_lock(&server_state.lock);
    server_state.active_connections--;
    pthread_cond_signal(&server_state.cond);
    pthread_mutex_unlock(&server_state.lock);

    close(sock);
    return NULL;
}

void request_list(int sock) {
    uint32_t status = 0x0;
    int maxSize = 1024;
    int currentSize = 0;
    char *fileList = malloc(maxSize);
    if (!fileList) {
        status = 0x4;
    } else {
        listFilesRecursively("./myserver", &fileList, &currentSize, &maxSize, strlen("./myserver/"));

        status = htonl(status);
        send(sock, &status, sizeof(status), 0);
        uint32_t response_size = htonl(currentSize);
        send(sock, &response_size, sizeof(response_size), 0);
        send(sock, fileList, currentSize, 0);

        free(fileList);
    }

    if (status != 0x0) {
        status = htonl(status);
        send(sock, &status, sizeof(status), 0);
    }

    log_operation("LIST", NULL, NULL);

}

void listFilesRecursively(char *basePath, char **fileList, int *currentSize, int *maxSize, int baseOffset) {
    char path[1000];
    struct dirent *dp;
    DIR *dir = opendir(basePath);
    struct stat path_stat;

    if (!dir) 
        return;

    while ((dp = readdir(dir)) != NULL) {
        if (strcmp(dp->d_name, ".") != 0 && strcmp(dp->d_name, "..") != 0) {
            strcpy(path, basePath);
            strcat(path, "/");
            strcat(path, dp->d_name);

            stat(path, &path_stat); 
            if (!S_ISDIR(path_stat.st_mode)) { 
                char *relativePath = path + baseOffset;
                int neededSize = *currentSize + strlen(relativePath) + 1;
                if (neededSize > *maxSize) {
                    *maxSize = neededSize * 2;
                    *fileList = realloc(*fileList, *maxSize);
                }

                strcpy(*fileList + *currentSize, relativePath);
                *currentSize += strlen(relativePath) + 1;
            }

            if (S_ISDIR(path_stat.st_mode)) {
                listFilesRecursively(path, fileList, currentSize, maxSize, baseOffset);
            }
        }
    }

    closedir(dir);
}

void download_file(int sock) {
    uint32_t path_len;
    char file_path[1024];
    FILE *file;
    char buffer[1024];
    uint32_t file_size, status;

    recv(sock, &path_len, sizeof(path_len), 0);
    path_len = ntohl(path_len);

    recv(sock, file_path, path_len, 0);

    file = fopen(file_path, "rb");
    if (file == NULL) {
        status = htonl(0x1); 
        send(sock, &status, sizeof(status), 0);
        return;
    }

    fseek(file, 0, SEEK_END);
    file_size = ftell(file);
    fseek(file, 0, SEEK_SET);

    status = htonl(0x0); 
    send(sock, &status, sizeof(status), 0);
    file_size = htonl(file_size);
    send(sock, &file_size, sizeof(file_size), 0);

    while (!feof(file)) {
        int bytes_read = fread(buffer, 1, sizeof(buffer), file);
        send(sock, buffer, bytes_read, 0);
    }

    log_operation("DOWNLOAD", file_path, NULL);

    fclose(file);
}

int is_safe_path(const char *path, const char *base_path) {
    char real_path[PATH_MAX];
    char real_base[PATH_MAX];

    if (realpath(path, real_path) == NULL || realpath(base_path, real_base) == NULL) {
        return 0; 
    }

    return strncmp(real_path, real_base, strlen(real_base)) == 0;
}

void upload_file(int sock) {
    uint32_t path_len, status = 0;
    char file_name[1024], source_path[PATH_MAX], dest_path[PATH_MAX];
    FILE *source_file = NULL, *dest_file = NULL;

    if (recv(sock, &path_len, sizeof(path_len), 0) <= 0 || recv(sock, file_name, ntohl(path_len), 0) <= 0) {
        perror("Failed to receive file name");
        status = 1; 
        send(sock, &status, sizeof(status), 0);
        return;
    }
    snprintf(source_path, sizeof(source_path), "%s", file_name);
    snprintf(dest_path, sizeof(dest_path), "./myserver/%s", file_name);

    source_file = fopen(source_path, "rb");
    if (source_file == NULL) {
        perror("Cannot open source file for reading");
        status = 2; 
        send(sock, &status, sizeof(status), 0);
        return;
    }

    dest_file = fopen(dest_path, "wb");
    if (dest_file == NULL) {
        perror("Cannot open destination file for writing");
        status = 3;
        fclose(source_file);
        send(sock, &status, sizeof(status), 0);
        return;
    }

    char buffer[1024];
    int bytes_read;
    while ((bytes_read = fread(buffer, 1, sizeof(buffer), source_file)) > 0) {
        fwrite(buffer, 1, bytes_read, dest_file);
    }

    fclose(source_file);
    fclose(dest_file);

    status = 0; 
    send(sock, &status, sizeof(status), 0);

    log_operation("UPLOAD", dest_path, NULL);
}

void delete_file(int sock) {
    uint32_t path_len, status;
    char client_path[1024];
    char server_path[PATH_MAX];

    recv(sock, &path_len, sizeof(path_len), 0);
    path_len = ntohl(path_len);
    recv(sock, client_path, path_len, 0);

    snprintf(server_path, sizeof(server_path), "./myserver/%s", client_path);

    if (!is_safe_path(server_path, "./myserver/")) {
        status = htonl(1);
        send(sock, &status, sizeof(status), 0);
        return;
    }

    if (remove(server_path) == 0) {
        status = htonl(0);
    } else {
        perror("Error deleting file");
        status = htonl(1);
    }

    send(sock, &status, sizeof(status), 0);

    log_operation("DELETE", server_path, NULL);
}

void move_file(int sock) {
    uint32_t source_path_len, destination_path_len, status;
    char source_path[1024], destination_path[1024];
    char full_source_path[PATH_MAX], full_destination_path[PATH_MAX];

    recv(sock, &source_path_len, sizeof(source_path_len), 0);
    source_path_len = ntohl(source_path_len);
    recv(sock, source_path, source_path_len, 0);

    recv(sock, &destination_path_len, sizeof(destination_path_len), 0);
    destination_path_len = ntohl(destination_path_len);
    recv(sock, destination_path, destination_path_len, 0);

    snprintf(full_source_path, sizeof(full_source_path), "./myserver/%s", source_path);
    snprintf(full_destination_path, sizeof(full_destination_path), "./myserver/%s", destination_path);

    char *dir_path = strdup(full_destination_path);
    if (dir_path != NULL) {
        char *dir_name = dirname(dir_path);
        struct stat st;
        if (stat(dir_name, &st) == -1) {
            if (mkdir(dir_name, 0700) != 0) {
                perror("Failed to create directory");
                status = htonl(1);
                send(sock, &status, sizeof(status), 0);
                free(dir_path);
                return;
            }
        }
        free(dir_path);
    } else {
        perror("strdup failed");
        status = htonl(1);
        send(sock, &status, sizeof(status), 0);
        return;
    }

    if (rename(full_source_path, full_destination_path) == 0) {
        status = htonl(0);
    } else {
        perror("Error moving file");
        status = htonl(1);
    }

    send(sock, &status, sizeof(status), 0);
    log_operation("MOVE", full_destination_path, NULL);
}

void update_file(int sock) {
    uint32_t path_len, offset, size, new_content_len, status;
    char file_path[1024], new_content[1024];
    char full_path[PATH_MAX];
    FILE *file;

    recv(sock, &path_len, sizeof(path_len), 0);
    path_len = ntohl(path_len);
    recv(sock, file_path, path_len, 0);
    recv(sock, &offset, sizeof(offset), 0);
    offset = ntohl(offset);
    recv(sock, &size, sizeof(size), 0);
    size = ntohl(size);
    recv(sock, &new_content_len, sizeof(new_content_len), 0);
    new_content_len = ntohl(new_content_len);
    recv(sock, new_content, new_content_len, 0);

    snprintf(full_path, sizeof(full_path), "./myserver/%s", file_path);

    if (!is_safe_path(full_path, "./myserver/")) {
        status = htonl(1);
        send(sock, &status, sizeof(status), 0);
        return;
    }

    file = fopen(full_path, "r+b");
    if (file == NULL) {
        status = htonl(1);
        send(sock, &status, sizeof(status), 0);
        perror("Error opening file");
        return;
    }

    fseek(file, offset, SEEK_SET);
    if (fwrite(new_content, 1, size, file) != size) {
        status = htonl(1);
    } else {
        status = htonl(0);
    }

    fclose(file);

    send(sock, &status, sizeof(status), 0);

    log_operation("UPDATE", full_path, NULL);
}

bool file_contains_word(const char *file_path, const char *word) {
    FILE *file = fopen(file_path, "r");
    if (file == NULL) {
        return false;
    }

    char buffer[1024];
    bool found = false;

    while (fgets(buffer, sizeof(buffer), file)) {
        if (strstr(buffer, word) != NULL) {
            found = true;
            break;
        }
    }

    fclose(file);
    return found;
}

void search_in_directory(const char *base_path, const char *word, char *file_list, size_t list_size) {
    DIR *dir;
    struct dirent *entry;
    char path[PATH_MAX];
    struct stat statbuf;
    size_t base_length = strlen(base_path);

    if ((dir = opendir(base_path)) == NULL) {
        return;
    }

    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        snprintf(path, sizeof(path), "%s/%s", base_path, entry->d_name);
        if (stat(path, &statbuf) == 0) {
            if (S_ISREG(statbuf.st_mode) && file_contains_word(path, word)) {
                char *relative_path = path + 10;
                if (*relative_path == '/') relative_path++;

                strncat(file_list, relative_path, list_size - strlen(file_list) - 1);
                strncat(file_list, "\n", list_size - strlen(file_list) - 1);
            } else if (S_ISDIR(statbuf.st_mode)) {
                search_in_directory(path, word, file_list, list_size);
            }
        }
    }

    closedir(dir);
}

void search_files(int sock) {
    uint32_t word_len;
    char word[1024];
    char file_list[4096] = "";

    recv(sock, &word_len, sizeof(word_len), 0);
    word_len = ntohl(word_len);
    recv(sock, word, word_len, 0);

    search_in_directory("./myserver", word, file_list, sizeof(file_list));

    uint32_t status = htonl(0);
    send(sock, &status, sizeof(status), 0);
    send(sock, file_list, strlen(file_list) + 1, 0); 

    log_operation("SEARCH", NULL, word);
    
}

void log_operation(const char *operation, const char *file_path, const char *search_word) {
    pthread_mutex_lock(&log_mutex);

    FILE *log_file = fopen("server.log", "a");
    if (log_file == NULL) {
        perror("Error opening log file");
        pthread_mutex_unlock(&log_mutex);
        return;
    }

    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    char time_buffer[30];
    strftime(time_buffer, 30, "%Y-%m-%d %H:%M:%S", tm_info);

    if (file_path && search_word) {
        fprintf(log_file, "%s, %s, %s, %s\n", time_buffer, operation, file_path, search_word);
    } else if (file_path) {
        fprintf(log_file, "%s, %s, %s\n", time_buffer, operation, file_path);
    } else {
        fprintf(log_file, "%s, %s\n", time_buffer, operation);
    }

    fclose(log_file);
    pthread_mutex_unlock(&log_mutex);
}

int main(void) {
    int socket_desc, client_sock;
    struct sockaddr_in server_addr, client_addr; 
    socklen_t c;
    pthread_t thread_id;

    // Crearea socket-ului
    socket_desc = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_desc == -1) {
        perror("Could not create socket");
        exit(EXIT_FAILURE);
    }

    // Pregătirea structurii sockaddr_in
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(2000);

    // Legarea socket-ului
    if (bind(socket_desc, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind failed. Error");
        exit(EXIT_FAILURE);
    }

    // Ascultarea pentru clienți
    if (listen(socket_desc, MAX_CONNECTIONS) < 0) {
        perror("listen failed");
        exit(EXIT_FAILURE);
    }

    c = sizeof(struct sockaddr_in);
    while ((client_sock = accept(socket_desc, (struct sockaddr *)&client_addr, &c))) {
        pthread_mutex_lock(&server_state.lock);
        while (server_state.active_connections >= MAX_CONNECTIONS) {
            printf("Server la capacitate maxima, punem clientul in asteptare.\n");
            pthread_cond_wait(&server_state.cond, &server_state.lock);
        }

        server_state.active_connections++;
        pthread_mutex_unlock(&server_state.lock);

        int *new_sock = malloc(sizeof(int));
        if (new_sock == NULL) {
            perror("Failed to allocate memory for new socket");
            continue;
        }
        *new_sock = client_sock;

        if (pthread_create(&thread_id, NULL, client_handler, (void*) new_sock) < 0) {
            perror("Could not create thread");
            free(new_sock);
        }

        pthread_detach(thread_id); 
    }

    if (client_sock < 0) {
        perror("accept failed");
        exit(EXIT_FAILURE);
    }

    return 0;
}