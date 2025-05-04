void GPIO_init(void) {
    RCC->AHB1ENR |= (1u << 3); // Active horloge pour GPIOD

    GPIOD->MODER &= ~(1u << 25);
    GPIOD->MODER |= (1u << 24); // PD12 en mode sortie

    GPIOD->OSPEEDR &= ~(1u << 25);
    GPIOD->OSPEEDR &= ~(1u << 24); // Vitesse lente

    GPIOD->PUPDR &= ~(1u << 25);
    GPIOD->PUPDR |= (1u << 24); // Pull-up

    GPIOD->OTYPER &= ~(1u << 12); // Push-pull
    GPIOD->ODR &= ~(1u << 12);    // LED éteinte
}



/........................................................UART……………………………………………*/



// Configure l’USART2 pour la communication avec le module GSM
void USART2_Init(void) {
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;

    // PA2 (TX), PA3 (RX)
    GPIOA->MODER |= (1u << 5);
    GPIOA->MODER &= ~(1u << 4);
    GPIOA->MODER |= (1u << 7);
    GPIOA->MODER &= ~(1u << 6);
    GPIOA->AFR[0] = 0x7700; // AF7 pour USART2

    USART2->CR1 |= 0x200C;  // Enable USART + RX/TX
    USART2->BRR = 0x0681;   // Baudrate ~9600 pour 16 MHz
}


// Envoie un caractère via USART2
void UART2_SendChar(int ch) {
    USART2->DR = (uint32_t)ch;
    while (!(USART2->SR & (1u << 6))); // Attente fin d’envoi
}

// Envoie une chaîne de caractères
void USART2_SendString(char *str) {
    while (*str) {
        UART2_SendChar(*str++);
    }
}

// Vérifie s’il y a un caractère reçu
int uart2_available(void) {
    return ((USART2->SR) & USART_SR_RXNE) ? 1 : 0;
}

// Lit un caractère reçu
unsigned char UART2_GetChar(void) {
    while (!(USART2->SR & USART_SR_RXNE));
    return (unsigned char)(USART2->DR);
}


// Boucle de délai simple (non précise, bloquante)
void delay(int d) {
    int i;
    for (; d > 0; d--) {
        for (i = 0; i < 2657; i++);
    }
}



/........................................................GSM……………………………………………*/

void configSIM808(void) {
    USART2_SendString("AT+CLIP=1\r\n");      // Affichage numéro appelant
    delay(200);
    USART2_SendString("AT+CNMI=2,1,0,0,0\r\n"); // Réception automatique SMS
    delay(200);
    USART2_SendString("AT+CMGF=1\r\n");      // Mode texte pour SMS
    delay(200);
    USART2_SendString("AT&W\r\n");           // Sauvegarde la config
    delay(200);
}




// Compose un numéro (appel vocal)
void GSM_MakeCall(char * PhoneNumber) {
    char *prefix = "ATD";
    char *suffix = ";\r\n";
    size_t len = strlen(prefix) + strlen(PhoneNumber) + strlen(suffix) + 1;

    char *full_message = malloc(len);
    if (full_message == NULL) return;

    strcpy(full_message, prefix);
    strcat(full_message, PhoneNumber);
    strcat(full_message, suffix);

    USART2_SendString(full_message);
    free(full_message);

}
// Envoie un SMS à un numéro donné
void GSM_SendSms(char* PhoneNumber, char* text) {
    const char* prefix = "AT+CMGS=\"";
    const char* suffix = "\"\r";
    size_t cmd_len = strlen(prefix) + strlen(PhoneNumber) + strlen(suffix) + 1;

    char* command = malloc(cmd_len);
    if (command == NULL) return;

    strcpy(command, prefix);
    strcat(command, PhoneNumber);
    strcat(command, suffix);

    USART2_SendString("AT+CMGF=1\r");
    USART2_SendString(command);
    free(command);

    {
        char received;
        uint32_t timeout = 2000000;
        int prompt_recu = 0;

        while (timeout--) {
            if (uart2_available()) {
                received = UART2_GetChar();
                if (received == '>') { // Attente du prompt de saisie
                    prompt_recu = 1;
                    break;
                }
            }
        }

        if (prompt_recu) {
            USART2_SendString(text);
            UART2_SendChar(0x1A); // Ctrl+Z : fin du SMS
        } else {
            USART2_SendString("PROMPT non recu\r\n");
        }
    }
}








// Vérifie si un appel a été reçu du numéro donné
int phoneNum(char * PhoneNumber) {
    char buffer[128];
    int idx = 0;
    char incoming;
    int i;

    for (i = 0; i < 128; i++) buffer[i] = 0;

    while (1) {
        if (uart2_available()) {
            incoming = UART2_GetChar();

            if (incoming == '\n' || incoming == '\r') {
                buffer[idx] = '\0';

                if (strstr(buffer, "+CLIP:") != NULL) {
                    char *start = strchr(buffer, '\"');
                    if (start) {
                        start++;
                        char *end = strchr(start, '\"');
                        if (end) {
                            *end = '\0';
                            if (strcmp(start, PhoneNumber) == 0) {
                                return 1; // Appel détecté
                            }
                        }
                    }
                }

                idx = 0;
                memset(buffer, 0, sizeof(buffer));
            } else {
                if (idx < (int)(sizeof(buffer) - 1)) {
                    buffer[idx++] = incoming;
                }
            }
        }
    }
}


/*........................................................GPS……………………………………………*/


// Active le module GPS via commande AT
void GPS_config(void) {
   
    // Active le GPS (mode ON)
    USART2_SendString("AT+CGPSPWR=1\r\n");
    delay(1000);  // Petit délai pour laisser le temps au GPS de démarrer

}


// Lit une trame GPS complète après commande AT+CGPSINF=0
// Retourne 1 si lecture réussie, 0 sinon
int GPS_readInfo(char* buffer, int buffer_size) {
    char c;
    int idx = 0;
    int found = 0;
    int timeout = 3000000;  // Timeout

    USART2_SendString("AT+CGPSINF=0\r\n");

    while (timeout--) {
        if (uart2_available()) {
            c = UART2_GetChar();

            // Construction ligne par ligne
            if (idx < buffer_size - 1) {
                buffer[idx++] = c;
            }

            // Fin de ligne détectée
            if (c == '\n') {
                buffer[idx] = '\0';

                // Vérifie si la ligne contient la trame GPS
                if (strstr(buffer, "+CGPSINF:") != NULL) {
                    return 1; // Trame trouvée
                } else {
                    // Reset pour lire la ligne suivante
                    idx = 0;
                }
            }
        }
    }

    return 0; // Pas de trame reçue dans le délai
}



// Extrait Latitude, Longitude, Altitude, Date et Heure depuis la trame GPS
void GPS_parseInfo(const char* trame, char* latitude, char* longitude, char* altitude, char* date) {
    char buffer[128];
    strncpy(buffer, trame, sizeof(buffer));
    buffer[sizeof(buffer)-1] = '\0'; // sécurité

    char* token;
    int field = 0;

    token = strtok(buffer, ",");
    while (token != NULL) {
        switch (field) {
            case 1: // Latitude
                strcpy(latitude, token);
                break;
            case 2: // Longitude
                strcpy(longitude, token);
                break;
            case 3: // Altitude
                strcpy(altitude, token);
                break;
            case 4: // Date et heure
                strcpy(date, token);
                break;
         
        }

        token = strtok(NULL, ",");
        field++;
    }
}



Scénario 1

#include "stm32f4xx.h"
#include <string.h>
#include <stdlib.h>

/* === Prototypes des fonctions === */
void USART2_Init(void);                   // Initialisation de l'USART2
void GPIO_init(void);                    // Configuration de la LED (PD12)
void UART2_SendChar(int ch);            // Envoi d’un caractère
unsigned char UART2_GetChar(void);      // Réception d’un caractère
void USART2_SendString(char *str);      // Envoi d’une chaîne de caractères
int uart2_available(void);              // Vérifie si un caractère est disponible
void delay(int d);                      // Fonction de temporisation (bloquante)
void configSIM808(void);                // Configuration initiale du module GSM
void GSM_MakeCall(char * PhoneNumber);  // Fonction pour passer un appel
void GSM_SendSms(char* PhoneNumber, char* text); // Fonction pour envoyer un SMS
int phoneNum(char * PhoneNumber);       // Vérifie si un appel est reçu du numéro donné
void GPS_config(void);
int GPS_readInfo(char* buffer, int buffer_size);
void GPS_parseInfo(const char* trame, char* latitude, char* longitude, char* altitude, char* date);
void HTTP_Post(char* url, char* data);
char gps_trame[128];
char lat[20], lon[20], alt[10], date[10];
int count=0;


/*................. Scénario 1  ......................*/
int main(void) {
GPIO_init();
USART2_Init();
configSIM808();
while(1){
  GPIOD->ODR &= ~(1u << 12); // Éteint LED si erreur
	GSM_MakeCall("98377000");
	GPIOD->ODR |= (1u << 12); // active LED 
	delay(30000);

}	

}
