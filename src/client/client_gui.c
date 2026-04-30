#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <locale.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <gtk/gtk.h>

#include "../../include/common.h"

int sock;
char name[32];

GtkWidget *text_view;
GtkWidget *entry;
GtkTextBuffer *text_buffer;
GtkWidget *emoji_popover;
GtkWidget *users_list_box;

const char *emojis[] = {
    "\xF0\x9F\x98\x80",
    "\xF0\x9F\x98\x82",
    "\xF0\x9F\x98\x8D",
    "\xF0\x9F\x98\x8E",
    "\xF0\x9F\x91\x8D",
    "\xE2\x9D\xA4\xEF\xB8\x8F",
    "\xF0\x9F\x94\xA5",
    "\xF0\x9F\x8E\x89",
    "\xF0\x9F\x98\xA2",
    "\xF0\x9F\xA5\xB0",
    "\xF0\x9F\x98\xA1",
    "\xF0\x9F\xA4\x94",
    "\xF0\x9F\x99\x8F",
    "\xF0\x9F\x92\xAA",
    "\xF0\x9F\x91\x8B",
    "\xF0\x9F\x92\x80",
    "\xF0\x9F\x98\xAD",
    "\xF0\x9F\xA4\xA3",
    "\xF0\x9F\x98\x98",
    "\xF0\x9F\x98\x8A",
    "\xF0\x9F\x8E\x82",
    "\xF0\x9F\x8D\x95",
    "\xE2\x98\x95",
    "\xF0\x9F\x90\xA7",
    NULL
};

void apply_font(GtkWidget *widget) {
    PangoFontDescription *font_desc;

    font_desc = pango_font_description_from_string("Noto Color Emoji 13, Sans 13");
    gtk_widget_override_font(widget, font_desc);
    pango_font_description_free(font_desc);
}

const char *get_color_by_name(const char *username) {
    static const char *colors[] = {
        "#2E86DE",
        "#E74C3C",
        "#27AE60",
        "#8E44AD",
        "#E67E22",
        "#16A085",
        "#C0392B",
        "#2980B9",
        "#D35400",
        "#7D3C98"
    };

    unsigned int sum = 0;

    for (int i = 0; username[i] != '\0'; i++) {
        sum += (unsigned char)username[i];
    }

    return colors[sum % 10];
}

GtkTextTag *get_or_create_user_tag(const char *username) {
    GtkTextTagTable *table = gtk_text_buffer_get_tag_table(text_buffer);

    char tag_name[128];

    snprintf(tag_name, sizeof(tag_name), "user_%s", username);

    GtkTextTag *tag = gtk_text_tag_table_lookup(table, tag_name);

    if (tag == NULL) {
        tag = gtk_text_buffer_create_tag(
            text_buffer,
            tag_name,
            "foreground",
            get_color_by_name(username),
            "weight",
            PANGO_WEIGHT_BOLD,
            NULL
        );
    }

    return tag;
}

void insert_plain_text(const char *text) {
    GtkTextIter end;

    gtk_text_buffer_get_end_iter(text_buffer, &end);
    gtk_text_buffer_insert(text_buffer, &end, text, -1);
}

void insert_tagged_text(const char *text, GtkTextTag *tag) {
    GtkTextIter end;

    gtk_text_buffer_get_end_iter(text_buffer, &end);
    gtk_text_buffer_insert_with_tags(text_buffer, &end, text, -1, tag, NULL);
}

void insert_colored_message(const char *text) {
    GtkTextTag *system_tag = gtk_text_buffer_create_tag(
        text_buffer,
        NULL,
        "foreground",
        "#7F8C8D",
        "style",
        PANGO_STYLE_ITALIC,
        NULL
    );

    GtkTextTag *private_tag = gtk_text_buffer_create_tag(
        text_buffer,
        NULL,
        "foreground",
        "#C0392B",
        "weight",
        PANGO_WEIGHT_BOLD,
        NULL
    );

    if (strstr(text, "🟢") != NULL || strstr(text, "🔴") != NULL || strstr(text, "===") != NULL) {
        insert_tagged_text(text, system_tag);
        return;
    }

    if (strstr(text, "💬") != NULL || strstr(text, "ЛС") != NULL) {
        insert_tagged_text(text, private_tag);
        return;
    }

    const char *close_bracket = strchr(text, ']');

    if (close_bracket == NULL) {
        insert_plain_text(text);
        return;
    }

    const char *name_start = close_bracket + 2;

    if (*name_start == '\0') {
        insert_plain_text(text);
        return;
    }

    const char *colon = strchr(name_start, ':');

    if (colon == NULL) {
        insert_plain_text(text);
        return;
    }

    char time_part[64];
    char username[64];

    size_t time_len = name_start - text;

    if (time_len >= sizeof(time_part)) {
        time_len = sizeof(time_part) - 1;
    }

    strncpy(time_part, text, time_len);
    time_part[time_len] = '\0';

    size_t name_len = colon - name_start;

    if (name_len >= sizeof(username)) {
        name_len = sizeof(username) - 1;
    }

    strncpy(username, name_start, name_len);
    username[name_len] = '\0';

    insert_plain_text(time_part);

    GtkTextTag *user_tag = get_or_create_user_tag(username);
    insert_tagged_text(username, user_tag);

    insert_plain_text(colon);
}

gboolean append_text(gpointer user_data) {
    char *text = (char*)user_data;

    insert_colored_message(text);

    GtkTextMark *mark = gtk_text_buffer_get_insert(text_buffer);

    gtk_text_view_scroll_to_mark(
        GTK_TEXT_VIEW(text_view),
        mark,
        0.0,
        FALSE,
        0.0,
        0.0
    );

    g_free(text);
    return FALSE;
}

void clear_users_list() {
    GList *children = gtk_container_get_children(GTK_CONTAINER(users_list_box));

    for (GList *iter = children; iter != NULL; iter = iter->next) {
        gtk_widget_destroy(GTK_WIDGET(iter->data));
    }

    g_list_free(children);
}

gboolean update_users_list(gpointer user_data) {
    char *data = (char*)user_data;

    clear_users_list();

    char *copy = g_strdup(data);
    char *token = strtok(copy, "|");

    while (token != NULL) {
        if (strlen(token) > 0) {
            char label_text[128];

            snprintf(label_text, sizeof(label_text), "🟢 %s", token);

            GtkWidget *label = gtk_label_new(label_text);
            gtk_widget_set_halign(label, GTK_ALIGN_START);
            gtk_widget_set_margin_start(label, 8);
            gtk_widget_set_margin_top(label, 4);
            gtk_widget_set_margin_bottom(label, 4);

            apply_font(label);

            gtk_list_box_insert(GTK_LIST_BOX(users_list_box), label, -1);
        }

        token = strtok(NULL, "|");
    }

    gtk_widget_show_all(users_list_box);

    g_free(copy);
    g_free(data);

    return FALSE;
}

void process_received_text(char *msg) {
    if (strncmp(msg, "@@USERS@@", 9) == 0) {
        char *users_data = g_strdup(msg + 9);

        users_data[strcspn(users_data, "\n")] = '\0';

        g_idle_add((GSourceFunc)update_users_list, users_data);
        return;
    }

    if (g_utf8_validate(msg, -1, NULL)) {
        char *msg_copy = g_strdup(msg);
        g_idle_add((GSourceFunc)append_text, msg_copy);
    } else {
        char *fixed = g_locale_to_utf8(msg, -1, NULL, NULL, NULL);

        if (fixed != NULL) {
            g_idle_add((GSourceFunc)append_text, fixed);
        }
    }
}

void *receive_messages(void *arg) {
    (void)arg;

    char msg[BUFFER_SIZE];
    int bytes;

    while ((bytes = recv(sock, msg, BUFFER_SIZE - 1, 0)) > 0) {
        msg[bytes] = '\0';

        char *line = strtok(msg, "\n");

        while (line != NULL) {
            char line_with_newline[BUFFER_SIZE];

            snprintf(line_with_newline, sizeof(line_with_newline), "%s\n", line);
            process_received_text(line_with_newline);

            line = strtok(NULL, "\n");
        }
    }

    return NULL;
}

void send_message(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;

    const char *text = gtk_entry_get_text(GTK_ENTRY(entry));

    if (strlen(text) == 0) {
        return;
    }

    send(sock, text, strlen(text), 0);
    gtk_entry_set_text(GTK_ENTRY(entry), "");
}

void on_emoji_clicked(GtkButton *button, gpointer user_data) {
    (void)button;

    const char *emoji = (const char*)user_data;
    const char *current = gtk_entry_get_text(GTK_ENTRY(entry));

    char *new_text = g_strdup_printf("%s%s", current, emoji);

    gtk_entry_set_text(GTK_ENTRY(entry), new_text);
    gtk_editable_set_position(GTK_EDITABLE(entry), -1);

    g_free(new_text);

    gtk_widget_hide(emoji_popover);
}

void on_emoji_button_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    (void)user_data;

    if (gtk_widget_get_visible(emoji_popover)) {
        gtk_widget_hide(emoji_popover);
    } else {
        gtk_widget_show_all(emoji_popover);
    }
}

void on_window_destroy(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;

    send(sock, "/exit", strlen("/exit"), 0);
    close(sock);
    gtk_main_quit();
}

void on_entry_activate(GtkEntry *entry_widget, gpointer data) {
    (void)entry_widget;
    (void)data;

    send_message(NULL, NULL);
}

GtkWidget* create_emoji_popover(GtkWidget *relative_to) {
    GtkWidget *popover = gtk_popover_new(relative_to);
    gtk_popover_set_position(GTK_POPOVER(popover), GTK_POS_TOP);

    GtkWidget *grid = gtk_grid_new();

    gtk_grid_set_row_homogeneous(GTK_GRID(grid), TRUE);
    gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
    gtk_grid_set_row_spacing(GTK_GRID(grid), 5);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 5);

    gtk_container_set_border_width(GTK_CONTAINER(grid), 8);

    int row = 0;
    int col = 0;

    for (int i = 0; emojis[i] != NULL; i++) {
        GtkWidget *btn = gtk_button_new_with_label(emojis[i]);

        gtk_widget_set_size_request(btn, 46, 46);
        apply_font(btn);

        g_signal_connect(
            btn,
            "clicked",
            G_CALLBACK(on_emoji_clicked),
            (gpointer)emojis[i]
        );

        gtk_grid_attach(GTK_GRID(grid), btn, col, row, 1, 1);

        col++;

        if (col >= 6) {
            col = 0;
            row++;
        }
    }

    gtk_container_add(GTK_CONTAINER(popover), grid);

    return popover;
}

int main(int argc, char *argv[]) {
    setlocale(LC_ALL, "");

    gtk_init(&argc, &argv);

    sock = socket(AF_INET, SOCK_STREAM, 0);

    if (sock < 0) {
        perror("socket");
        exit(1);
    }

    struct sockaddr_in addr;

    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = inet_addr("127.0.0.1");

    if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        GtkWidget *dialog = gtk_message_dialog_new(
            NULL,
            GTK_DIALOG_MODAL,
            GTK_MESSAGE_ERROR,
            GTK_BUTTONS_OK,
            "Не удалось подключиться к серверу!\nУбедитесь, что сервер запущен."
        );

        gtk_dialog_run(GTK_DIALOG(dialog));
        gtk_widget_destroy(dialog);

        return 1;
    }

    char welcome[BUFFER_SIZE];
    recv(sock, welcome, sizeof(welcome), 0);

    GtkWidget *dialog = gtk_dialog_new_with_buttons(
        "Вход в чат",
        NULL,
        GTK_DIALOG_MODAL,
        "Подключиться",
        GTK_RESPONSE_ACCEPT,
        NULL
    );

    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    GtkWidget *label = gtk_label_new("Введите ваше имя:");
    GtkWidget *entry_name = gtk_entry_new();

    apply_font(label);
    apply_font(entry_name);

    gtk_box_pack_start(GTK_BOX(content), label, FALSE, FALSE, 5);
    gtk_box_pack_start(GTK_BOX(content), entry_name, FALSE, FALSE, 5);

    gtk_widget_show_all(dialog);

    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        const char *input = gtk_entry_get_text(GTK_ENTRY(entry_name));

        strncpy(name, input, sizeof(name) - 1);
        name[sizeof(name) - 1] = '\0';

        send(sock, name, strlen(name), 0);
    } else {
        close(sock);
        return 0;
    }

    gtk_widget_destroy(dialog);

    GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);

    char title[100];

    snprintf(title, sizeof(title), "Чат-бот - %s", name);

    gtk_window_set_title(GTK_WINDOW(window), title);
    gtk_window_set_default_size(GTK_WINDOW(window), 800, 500);

    g_signal_connect(window, "destroy", G_CALLBACK(on_window_destroy), NULL);

    GtkWidget *main_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_container_add(GTK_CONTAINER(window), main_hbox);

    GtkWidget *sidebar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
    gtk_widget_set_size_request(sidebar, 190, -1);
    gtk_container_set_border_width(GTK_CONTAINER(sidebar), 8);

    GtkWidget *users_title = gtk_label_new("Пользователи");
    gtk_widget_set_halign(users_title, GTK_ALIGN_START);
    apply_font(users_title);

    users_list_box = gtk_list_box_new();

    gtk_box_pack_start(GTK_BOX(sidebar), users_title, FALSE, FALSE, 5);
    gtk_box_pack_start(GTK_BOX(sidebar), users_list_box, TRUE, TRUE, 5);

    gtk_box_pack_start(GTK_BOX(main_hbox), sidebar, FALSE, FALSE, 0);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
    gtk_container_set_border_width(GTK_CONTAINER(vbox), 8);

    gtk_box_pack_start(GTK_BOX(main_hbox), vbox, TRUE, TRUE, 0);

    text_view = gtk_text_view_new();

    gtk_text_view_set_editable(GTK_TEXT_VIEW(text_view), FALSE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(text_view), GTK_WRAP_WORD_CHAR);

    apply_font(text_view);

    text_buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text_view));

    GtkWidget *scrolled = gtk_scrolled_window_new(NULL, NULL);

    gtk_scrolled_window_set_policy(
        GTK_SCROLLED_WINDOW(scrolled),
        GTK_POLICY_AUTOMATIC,
        GTK_POLICY_AUTOMATIC
    );

    gtk_container_add(GTK_CONTAINER(scrolled), text_view);
    gtk_box_pack_start(GTK_BOX(vbox), scrolled, TRUE, TRUE, 0);

    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
    gtk_box_pack_start(GTK_BOX(vbox), hbox, FALSE, FALSE, 0);

    entry = gtk_entry_new();

    apply_font(entry);

    g_signal_connect(entry, "activate", G_CALLBACK(on_entry_activate), NULL);

    gtk_box_pack_start(GTK_BOX(hbox), entry, TRUE, TRUE, 0);

    GtkWidget *emoji_button = gtk_button_new_with_label("\xF0\x9F\x98\x8A");

    apply_font(emoji_button);

    g_signal_connect(
        emoji_button,
        "clicked",
        G_CALLBACK(on_emoji_button_clicked),
        NULL
    );

    gtk_box_pack_start(GTK_BOX(hbox), emoji_button, FALSE, FALSE, 0);

    emoji_popover = create_emoji_popover(emoji_button);

    GtkWidget *send_button = gtk_button_new_with_label("Отправить");

    apply_font(send_button);

    g_signal_connect(send_button, "clicked", G_CALLBACK(send_message), NULL);

    gtk_box_pack_start(GTK_BOX(hbox), send_button, FALSE, FALSE, 0);

    gtk_widget_show_all(window);

    pthread_t recv_thread;

    pthread_create(&recv_thread, NULL, receive_messages, NULL);
    pthread_detach(recv_thread);

    char greeting[512];

    snprintf(
        greeting,
        sizeof(greeting),
        "=== Добро пожаловать, %s! ===\n"
        "Доступные команды: /help, /time, /ping, /users, /info, /info имя, /msg имя сообщение\n"
        "Нажмите 😊 для выбора эмодзи!\n",
        name
    );

    append_text(g_strdup(greeting));

    gtk_main();

    close(sock);

    return 0;
}