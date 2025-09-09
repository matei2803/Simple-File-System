#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <stdlib.h>
#include <stdint.h>
#include <unistd.h>
#include <limits.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

void handle_list(int socket_desc);
void handle_download(int socket_desc);
void handle_upload(int socket_desc);
void handle_delete(int socket_desc);
void handle_move(int socket_desc);
void handle_update(int socket_desc);
void handle_search(int socket_desc);

int main(void) {
    struct sockaddr_in server_addr;
    uint32_t operation_code;
    int socket_desc;
    char command[256];

    // Setarea portului și adresei IP
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(2000);
    server_addr.sin_addr.s_addr = inet_addr("127.0.0.1");

    printf("Options:\n - list\n - download\n - upload\n - delete\n - move\n - update\n - search\n");

    while(1) {
        printf("Enter command: ");
        fgets(command, sizeof(command), stdin);
        command[strcspn(command, "\n")] = 0;

        if (strcmp(command, "") == 0) {
            fgets(command, sizeof(command), stdin);
            command[strcspn(command, "\n")] = 0;
        }

        if (strcmp(command, "list") == 0) {
            operation_code = 0x0;
        } else if (strcmp(command, "download") == 0) {
            operation_code = 0x1;
        } else if (strcmp(command, "upload") == 0) {
            operation_code = 0x2;
        } else if (strcmp(command, "delete") == 0) {
            operation_code = 0x4;
        } else if (strcmp(command, "move") == 0) {
            operation_code = 0x8;
        } else if (strcmp(command, "update") == 0) {
            operation_code = 0x10;
        } else if (strcmp(command, "search") == 0) {
            operation_code = 0x20;
        } else if (strcmp(command, "quit") == 0) {
            break;
        } else {
            printf("Unknown command\n");
            continue;
        }

        // Crearea și conectarea socketului
        socket_desc = socket(AF_INET, SOCK_STREAM, 0);
        if (socket_desc < 0) {
            perror("Unable to create socket");
            continue;
        }
        if (connect(socket_desc, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
            perror("Unable to connect");
            close(socket_desc);
            continue;
        }

        // Trimiterea codului de operație la server
        operation_code = htonl(operation_code);
        if (send(socket_desc, &operation_code, sizeof(operation_code), 0) < 0) {
            perror("Unable to send operation code");
            close(socket_desc);
            continue;
        }
        operation_code = ntohl(operation_code);

        // Gestionarea diferitelor operațiuni
        switch (operation_code) {
            case 0x0: // LIST
                handle_list(socket_desc);
                break;
            case 0x1: // DOWNLOAD
                handle_download(socket_desc);
                break;
            case 0x2: // UPLOAD
                handle_upload(socket_desc);
                break;
            case 0x4: // DELETE
                handle_delete(socket_desc);
                break;
            case 0x8: // MOVE
                handle_move(socket_desc);
                break;
            case 0x10: // UPDATE
                handle_update(socket_desc);
                break;
            case 0x20: // SEARCH
                handle_search(socket_desc);
                break;
            default:
                printf("Unknown operation: %x\n", operation_code);
        }
        close(socket_desc);
       
    }

    printf("Exiting program.\n");
    return 0;
}

int is_safe_path(const char *base_path) {
    char real_base[PATH_MAX];

    if (realpath(base_path, real_base) == NULL) {
        return 0;
    }

    return 1;
}

void handle_list(int socket_desc) {
    uint32_t status, response_size;

    if (recv(socket_desc, &status, sizeof(status), 0) <= 0) {
        perror("Error while receiving status or connection closed");
        return;
    }
    status = ntohl(status);

    if (status == 0x0) {
        if (recv(socket_desc, &response_size, sizeof(response_size), 0) <= 0) {
            perror("Error while receiving response size or connection closed");
            return;
        }
        response_size = ntohl(response_size);

        char *file_list = malloc(response_size);
        if (!file_list) {
            perror("Failed to allocate memory");
            return;
        }

        if (recv(socket_desc, file_list, response_size, 0) <= 0) {
            printf("Error while receiving file list or connection closed\n");
            free(file_list);
            return;
        }

        printf("Files on server:\n");
        char *ptr = file_list;
        while (ptr < file_list + response_size) {
            printf("%s\n", ptr);
            ptr += strlen(ptr) + 1; 
        }

        free(file_list);
    } else {
        printf("Server error: %x\n", status);
    }
}

void handle_download(int socket_desc) {
    uint32_t path_len, file_size, status;
    char file_path[1024];
    char full_path[PATH_MAX]; 

    printf("Enter the path of the file to download: ");
    scanf("%1023s", file_path);
    if (!is_safe_path("./myserver/")) {
        printf("Server directory issue.\n");
        return;
    }

    snprintf(full_path, sizeof(full_path), "./myserver/%s", file_path);

    const char *file_name = strrchr(file_path, '/');
    if (file_name == NULL) {
        file_name = file_path;
    } else {
        file_name++; 
    }

    path_len = strlen(full_path) + 1;
    uint32_t net_path_len = htonl(path_len);
    send(socket_desc, &net_path_len, sizeof(net_path_len), 0);
    send(socket_desc, full_path, path_len, 0);

    recv(socket_desc, &status, sizeof(status), 0);
    status = ntohl(status);
    if (status != 0x0) {
        printf("Server error or file not found: %x\n", status);
        return;
    }

    recv(socket_desc, &file_size, sizeof(file_size), 0);
    file_size = ntohl(file_size);

    if (file_size == 0) {
        printf("File is empty or not found.\n");
        return;
    }

    FILE *file = fopen(file_name, "wb");
    if (!file) {
        perror("Error opening file");
        return;
    }

    char buffer[1024];
    uint32_t total_received = 0;
    while (total_received < file_size) {
        int bytes_received = recv(socket_desc, buffer, sizeof(buffer), 0);
        if (bytes_received <= 0) {
            printf("Connection closed or error\n");
            break;
        }
        fwrite(buffer, 1, bytes_received, file);
        total_received += bytes_received;
    }

    fclose(file);
    if (total_received == file_size) {
        printf("File '%s' downloaded successfully.\n", file_name);
    } else {
        printf("File download incomplete.\n");
    }
}

void handle_upload(int socket_desc) {
    char file_path[1024];
    FILE *file;
    uint32_t path_len, file_size, status;
    char buffer[1024];

    printf("Enter the path of the file to upload: ");
    scanf("%1023s", file_path);

    file = fopen(file_path, "rb");
    if (file == NULL) {
        perror("Cannot open file");
        return;
    }

    fseek(file, 0, SEEK_END);
    file_size = ftell(file);
    fseek(file, 0, SEEK_SET);

    path_len = strlen(file_path) + 1;
    uint32_t net_path_len = htonl(path_len);
    uint32_t net_file_size = htonl(file_size);

    send(socket_desc, &net_path_len, sizeof(net_path_len), 0);
    send(socket_desc, file_path, path_len, 0);
    send(socket_desc, &net_file_size, sizeof(net_file_size), 0);

    while (!feof(file)) {
        int bytes_read = fread(buffer, 1, sizeof(buffer), file);
        send(socket_desc, buffer, bytes_read, 0);
    }

    fclose(file);

    recv(socket_desc, &status, sizeof(status), 0);
    status = ntohl(status);
    if (status == 0) {
        printf("File uploaded successfully.\n");
    } else {
        printf("Error uploading file.\n");
    }
}

void handle_delete(int socket_desc) {
    char file_path[1024];
    uint32_t path_len, status;

    printf("Enter the path of the file to delete: ");
    scanf("%1023s", file_path);

    path_len = strlen(file_path) + 1;
    uint32_t net_path_len = htonl(path_len);
    send(socket_desc, &net_path_len, sizeof(net_path_len), 0);
    send(socket_desc, file_path, path_len, 0);

    recv(socket_desc, &status, sizeof(status), 0);
    status = ntohl(status);

    if (status == 0) {
        printf("File deleted successfully.\n");
    } else {
        printf("Error deleting file.\n");
    }
}

void handle_move(int socket_desc) {
    char source_path[1024], destination_path[1024];
    uint32_t source_path_len, destination_path_len, status;

    printf("Enter the source file path: ");
    scanf("%1023s", source_path);
    source_path_len = strlen(source_path) + 1; 

    printf("Enter the destination file path: ");
    scanf("%1023s", destination_path);
    destination_path_len = strlen(destination_path) + 1; 

    uint32_t net_source_path_len = htonl(source_path_len);
    uint32_t net_destination_path_len = htonl(destination_path_len);
    send(socket_desc, &net_source_path_len, sizeof(net_source_path_len), 0);
    send(socket_desc, source_path, source_path_len, 0);
    send(socket_desc, &net_destination_path_len, sizeof(net_destination_path_len), 0);
    send(socket_desc, destination_path, destination_path_len, 0);

    recv(socket_desc, &status, sizeof(status), 0);
    status = ntohl(status);

    if (status == 0) {
        printf("File moved successfully.\n");
    } else {
        printf("Error moving file.\n");
    }
}

void handle_update(int socket_desc) {
    char file_path[1024], new_content[1024];
    uint32_t path_len, new_content_len, offset, size, status;

    printf("Enter the path of the file to update: ");
    scanf("%1023s", file_path);

    printf("Enter the offset and size for update: ");
    scanf("%u %u", &offset, &size);

    printf("Enter the new content: ");
    scanf("%1023s", new_content);

    path_len = strlen(file_path) + 1;
    new_content_len = strlen(new_content) + 1;
    uint32_t net_path_len = htonl(path_len);
    uint32_t net_offset = htonl(offset);
    uint32_t net_size = htonl(size);
    uint32_t net_new_content_len = htonl(new_content_len);
    send(socket_desc, &net_path_len, sizeof(net_path_len), 0);
    send(socket_desc, file_path, path_len, 0);
    send(socket_desc, &net_offset, sizeof(net_offset), 0);
    send(socket_desc, &net_size, sizeof(net_size), 0);
    send(socket_desc, &net_new_content_len, sizeof(net_new_content_len), 0);
    send(socket_desc, new_content, new_content_len, 0);

    recv(socket_desc, &status, sizeof(status), 0);
    status = ntohl(status);

    if (status == 0) {
        printf("File updated successfully.\n");
    } else {
        printf("Error updating file.\n");
    }
}

void handle_search(int socket_desc) {
    char word[1024];
    uint32_t word_len, status;
    char file_list[4096];

    printf("Enter the word to search: ");
    scanf("%1023s", word);

    word_len = strlen(word) + 1;
    uint32_t net_word_len = htonl(word_len);
    send(socket_desc, &net_word_len, sizeof(net_word_len), 0);
    send(socket_desc, word, word_len, 0);

    recv(socket_desc, &status, sizeof(status), 0);
    status = ntohl(status);

    if (status == 0) {
        recv(socket_desc, file_list, sizeof(file_list), 0);
        printf("Files containing the word '%s':\n%s\n", word, file_list);
    } else {
        printf("Error during search.\n");
    }
}