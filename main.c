#include "disco.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>

#define MAX_BLOQUES 1048576 //evitar excesos

struct Parametros{

    int tamano_disco_mb;
    int tamano_bloque_kb;
    int metodo;
    int rango_min_kb;
    int rango_max_kb;
    int nro_bloques;
};

static long long bloquesNecesarios(long long tam_kb, int tam_bloque_kb, int metodo){ //calcula la cantidad de bloques que usara cada archivo

    long long bytes_archivo = tam_kb * 1024LL;
    long long bytes_bloque  = (long long)tam_bloque_kb * 1024LL;

    if (metodo == enlazada){
        
        long long bytes_utiles = bytes_bloque - tamano_puntero;
        return (bytes_archivo + bytes_utiles - 1) / bytes_utiles;
    }
    if (metodo == indexada){

        return (bytes_archivo + bytes_bloque - 1) / bytes_bloque + 1;
    }

    return (bytes_archivo + bytes_bloque - 1) / bytes_bloque; //contigua
}

static int verificar(int argc, char *argv[], struct Parametros *p){ 

    //revisar integridad de los args

    if (argc != 6){

        fprintf(stderr, "Error: Deben ingresar 5 argumentos\n");
        return 0;
    }

    const char *nombres[5] = { //para mensaje de error en los argumentos
        "el tamano del disco", "el tamano de bloque", "el metodo",
        "el tamano minimo", "el tamano maximo"
    };

    int valores[5];
    int bien = 1;

    for (int i = 0; i < 5; i++){

        const char *texto = argv[i + 1];

        if (texto[0] == '\0'){

            fprintf(stderr, "Error: %s esta vacio.\n", nombres[i]);
            bien = 0;
            continue;
        }

        if (!isdigit((unsigned char)texto[0])){ //revisa que no tenga simbolos al inicio

            fprintf(stderr, "Error: %s (\"%s\") debe ser un numero entero\n", nombres[i], texto);
            bien = 0;
            continue;
        }

        char *fin;
        errno = 0; //error para numeros muy grandes en strtol
        long valor = strtol(texto, &fin, 10);

        if (*fin != '\0'){

            fprintf(stderr, "Error: %s (\"%s\") contiene caracteres no numericos\n", nombres[i], texto);
            bien = 0;
            continue;
        }
        if (errno == ERANGE || valor > INT_MAX){

            fprintf(stderr, "Error: %s (\"%s\") es demasiado grande\n", nombres[i], texto);
            bien = 0;
            continue;
        }

        valores[i] = (int)valor;
    }

    if (!bien) return 0;

    p->tamano_disco_mb  = valores[0];
    p->tamano_bloque_kb = valores[1];
    p->metodo           = valores[2];
    p->rango_min_kb     = valores[3];
    p->rango_max_kb     = valores[4];

    // revisa datos segun su naturaleza

    if (p->tamano_disco_mb <= 0){

        fprintf(stderr, "Error: el tamano del disco debe ser > 0 MB\n");
        bien = 0;
    }
    if (p->tamano_bloque_kb <= 0){

        fprintf(stderr, "Error: el tamano de bloque debe ser > 0 KB\n");
        bien = 0;
    }
    if (p->metodo != contigua && p->metodo != enlazada && p->metodo != indexada){

        fprintf(stderr, "Error: el metodo debe ser 0 (contigua), 1 (enlazada) o 2 (indexada)\n");
        bien = 0;
    }
    if (p->rango_min_kb <= 0){

        fprintf(stderr, "Error: el tamano minimo de archivo debe ser > 0 KB\n");
        bien = 0;
    }
    if (p->rango_max_kb < p->rango_min_kb){

        fprintf(stderr, "Error: el tamano maximo (%d KB) es menor que el minimo (%d KB)\n", p->rango_max_kb, p->rango_min_kb);
        bien = 0;
    }

    if (!bien) return 0;

    // coherencia de datos entre si

    long long disco_kb = (long long)p->tamano_disco_mb * 1024LL;

    if (p->tamano_bloque_kb > disco_kb){

        fprintf(stderr, "Error: el bloque (%d KB) es mas grande que el disco (%lld KB)\n", p->tamano_bloque_kb, disco_kb);
        return 0;
    }

    long long nro_bloques = disco_kb / p->tamano_bloque_kb;

    if (nro_bloques > MAX_BLOQUES){
        fprintf(stderr, "Error: los datos ingresados superan el limite de bloques (%d)\n", MAX_BLOQUES);
        return 0;
    }

    long long bloques_max = bloquesNecesarios(p->rango_max_kb, p->tamano_bloque_kb, p->metodo); 

    if (bloques_max > nro_bloques){ //verifica que un archivo grande no supere la cantidad de bloques

        fprintf(stderr, "Error: un archivo de %d KB supera la cantidad de bloques del disco (%lld)\n", p->rango_max_kb, nro_bloques);
        return 0;
    }

    //los punteros a los bloques de datos deben caber en un solo bloque indice
    if (p->metodo == indexada){

        long long capacidad_indice = (long long)p->tamano_bloque_kb * 1024LL / tamano_puntero;
        long long bloques_datos = bloques_max - 1;

        if (bloques_datos > capacidad_indice){

            fprintf(stderr, "Error: un archivo de %d KB necesita %lld punteros y un bloque indice solo admite %lld.\n", 
                p->rango_max_kb, bloques_datos, capacidad_indice);
            return 0;
        }
    }

    p->nro_bloques = (int)nro_bloques;
    return 1;
}

static int inicializarDisco(struct Disco *d, const struct Parametros *p){ //deja todos los bloques libres y reserva espacio para los archivos

    d->tamano = p->tamano_disco_mb;
    d->tamano_bloques = p->tamano_bloque_kb;
    d->nro_bloques = p->nro_bloques;
    d->metodo_asignacion = p->metodo;
    d->num_libres = p->nro_bloques;
    d->archivos_creados = 0;

    //cada archivo usa minimo un bloque asi que nunca habran mas archivos que bloques
    d->cantidad_archivos_disp = p->nro_bloques;

    d->bloque = malloc(sizeof(struct Bloque) * d->nro_bloques);

    if (d->bloque == NULL){

        fprintf(stderr, "Error: no se pudo reservar memoria para los bloques\n");
        return 0;
    }

    d->archivo = malloc(sizeof(struct Archivo) * d->cantidad_archivos_disp);

    if (d->archivo == NULL){

        fprintf(stderr, "Error: no se pudo reservar memoria para los archivos\n");
        free(d->bloque);
        return 0;
    }

    for (int i = 0; i < d->nro_bloques; i++){

        d->bloque[i].id = i;
        d->bloque[i].estado = libre;
        d->bloque[i].id_sig_bloque = -1;
        d->bloque[i].tabla_index = NULL;
        d->bloque[i].cantidad_index = 0;
    }

    for (int i = 0; i < d->cantidad_archivos_disp; i++){

        d->archivo[i].id = i;
        d->archivo[i].tamano = 0;
        d->archivo[i].base = -1;
        d->archivo[i].cantidad_bloques = 0;
        d->archivo[i].activo = 0;
    }

    return 1;
}

static void inicializarEstadisticas(struct Estadisticas *e){

    e->archivos_eliminados = 0;
    e->accesos_totales = 0;
    e->consultas = 0;

    e->suma_fragmentacion = 0.0;
    e->max_fragmentacion = 0.0;
    e->muestras_fragmentacion = 0;
}

static void liberarDisco(struct Disco *d){ //libera la memoria usada al terminar

    for (int i = 0; i < d->nro_bloques; i++){

        free(d->bloque[i].tabla_index); //solo tiene algo en los bloques indice
    }

    free(d->bloque);
    free(d->archivo);
}

static int asignarContigua(struct Disco *d, int cantidad){ //busca el primer hueco libre donde quepa el archivo (first fit)

    int inicio = -1;
    int seguidos = 0;

    for (int i = 0; i < d->nro_bloques; i++){

        if (d->bloque[i].estado == ocupado){

            seguidos = 0; //se corta el hueco
            continue;
        }

        if (seguidos == 0) inicio = i;
        seguidos++;

        if (seguidos == cantidad){

            for (int j = inicio; j < inicio + cantidad; j++){

                d->bloque[j].estado = ocupado;
            }

            d->num_libres -= cantidad;
            return inicio; //primer bloque del archivo
        }
    }

    return -1; //no hay hueco del tamano necesario
}

static void liberarContigua(struct Disco *d, const struct Archivo *a){ //libera desde la base los bloques seguidos del archivo

    for (int i = a->base; i < a->base + a->cantidad_bloques; i++){

        d->bloque[i].estado = libre;
    }

    d->num_libres += a->cantidad_bloques;
}

static int asignarEnlazada(struct Disco *d, int cantidad){ //toma bloques libres en cualquier parte y los encadena con punteros

    if (d->num_libres < cantidad) return -1; //no hay bloques suficientes

    int primero = -1;
    int anterior = -1;
    int asignados = 0;

    for (int i = 0; i < d->nro_bloques && asignados < cantidad; i++){

        if (d->bloque[i].estado == ocupado) continue;

        d->bloque[i].estado = ocupado;
        d->bloque[i].id_sig_bloque = -1; //por ahora es el ultimo de la cadena

        if (anterior == -1){

            primero = i;
        }
        else{

            d->bloque[anterior].id_sig_bloque = i; //el bloque anterior apunta a este
        }

        anterior = i;
        asignados++;
    }

    d->num_libres -= cantidad;
    return primero; //el archivo se recorre desde aqui
}

static void liberarEnlazada(struct Disco *d, const struct Archivo *a){ //recorre la cadena desde la base liberando cada bloque

    int actual = a->base;

    while (actual != -1){

        int siguiente = d->bloque[actual].id_sig_bloque;

        d->bloque[actual].estado = libre;
        d->bloque[actual].id_sig_bloque = -1;

        actual = siguiente;
    }

    d->num_libres += a->cantidad_bloques;
}

static int asignarIndexada(struct Disco *d, int cantidad){ //un bloque indice guarda los punteros a los bloques de datos

    if (d->num_libres < cantidad) return -1; //no hay bloques suficientes

    int datos = cantidad - 1; //el primero es el bloque indice

    int *tabla = malloc(sizeof(int) * datos);

    if (tabla == NULL){

        fprintf(stderr, "Error: no se pudo reservar memoria para la tabla indice\n");
        return -1;
    }

    int indice = -1;
    int asignados = 0;

    for (int i = 0; i < d->nro_bloques && asignados < datos; i++){

        if (d->bloque[i].estado == ocupado) continue;

        d->bloque[i].estado = ocupado;

        if (indice == -1){

            indice = i; //el primer libre queda como bloque indice
            continue;
        }

        tabla[asignados] = i; //se guarda el puntero al bloque de datos
        asignados++;
    }

    d->bloque[indice].tabla_index = tabla;
    d->bloque[indice].cantidad_index = datos;

    d->num_libres -= cantidad;
    return indice; //el archivo se encuentra a partir de su bloque indice
}

static void liberarIndexada(struct Disco *d, const struct Archivo *a){ //libera los bloques de datos de la tabla y despues el indice

    struct Bloque *indice = &d->bloque[a->base];

    for (int i = 0; i < indice->cantidad_index; i++){

        d->bloque[indice->tabla_index[i]].estado = libre;
    }

    free(indice->tabla_index);
    indice->tabla_index = NULL;
    indice->cantidad_index = 0;
    indice->estado = libre;

    d->num_libres += a->cantidad_bloques;
}

#define creado 1
#define sin_espacio 0
#define fragmentado -1

static int crearArchivo(struct Disco *d, const struct Parametros *p){ //crea un archivo de tamano aleatorio y le asigna bloques segun el metodo

    int tam = p->rango_min_kb + rand() % (p->rango_max_kb - p->rango_min_kb + 1);
    int cantidad = (int)bloquesNecesarios(tam, d->tamano_bloques, d->metodo_asignacion);

    if (d->num_libres < cantidad){

        printf("No hay espacio para un archivo de %d KB (necesita %d bloques y quedan %d libres)\n", tam, cantidad, d->num_libres);
        return sin_espacio;
    }

    int base = -1;

    if (d->metodo_asignacion == contigua) base = asignarContigua(d, cantidad);
    else if (d->metodo_asignacion == enlazada) base = asignarEnlazada(d, cantidad);
    else base = asignarIndexada(d, cantidad);

    if (base == -1){

        if (d->metodo_asignacion == contigua){ //hay bloques libres pero ningun hueco seguido alcanza

            printf("No se pudo asignar un archivo de %d KB: hay %d bloques libres pero ningun hueco de %d seguidos (fragmentacion externa)\n", tam, d->num_libres, cantidad);
            return fragmentado;
        }

        return sin_espacio; //solo pasa si fallo la memoria de la tabla indice
    }

    //busca un espacio desocupado en el arreglo de archivos, siempre hay porque cada archivo usa minimo un bloque
    int pos = 0;
    while (d->archivo[pos].activo) pos++;

    struct Archivo *a = &d->archivo[pos];

    a->id = d->archivos_creados; //id unico aunque se reutilice la posicion
    a->tamano = tam;
    a->base = base;
    a->cantidad_bloques = cantidad;
    a->activo = 1;

    d->archivos_creados++;

    printf("Archivo %d creado: %d KB, %d bloques, base en el bloque %d\n", a->id, a->tamano, a->cantidad_bloques, a->base);
    return creado;
}

static int eliminarArchivo(struct Disco *d, struct Estadisticas *e){ //elimina un archivo activo al azar y libera sus bloques

    int activos = 0;

    for (int i = 0; i < d->cantidad_archivos_disp; i++){

        if (d->archivo[i].activo) activos++;
    }

    if (activos == 0){

        printf("No hay archivos para eliminar\n");
        return 0;
    }

    int elegido = rand() % activos; //el n-esimo archivo activo
    int pos = -1;

    for (int i = 0; i < d->cantidad_archivos_disp; i++){

        if (!d->archivo[i].activo) continue;

        if (elegido == 0){

            pos = i;
            break;
        }

        elegido--;
    }

    struct Archivo *a = &d->archivo[pos];

    if (d->metodo_asignacion == contigua) liberarContigua(d, a);
    else if (d->metodo_asignacion == enlazada) liberarEnlazada(d, a);
    else liberarIndexada(d, a);

    a->activo = 0;
    e->archivos_eliminados++;

    printf("Archivo %d eliminado: se liberaron %d bloques (libres: %d)\n", a->id, a->cantidad_bloques, d->num_libres);
    return 1;
}

static int accederPosicion(struct Disco *d, struct Estadisticas *e){ //busca el bloque fisico de una posicion logica de un archivo al azar

    int activos = 0;

    for (int i = 0; i < d->cantidad_archivos_disp; i++){

        if (d->archivo[i].activo) activos++;
    }

    if (activos == 0){

        printf("No hay archivos para acceder\n");
        return 0;
    }

    int elegido = rand() % activos;
    int pos = -1;

    for (int i = 0; i < d->cantidad_archivos_disp; i++){

        if (!d->archivo[i].activo) continue;

        if (elegido == 0){

            pos = i;
            break;
        }

        elegido--;
    }

    struct Archivo *a = &d->archivo[pos];

    long long bytes_archivo = (long long)a->tamano * 1024LL;
    long long bytes_bloque = (long long)d->tamano_bloques * 1024LL;

    long long posicion = ((long long)rand() * RAND_MAX + rand()) % bytes_archivo; //byte logico dentro del archivo

    int logico = 0;   //numero de bloque dentro del archivo
    int fisico = -1;  //bloque real en el disco
    int accesos = 0;
    int *recorrido = NULL; //bloques leidos en enlazada, para mostrar el camino

    if (d->metodo_asignacion == contigua){

        //los bloques estan seguidos asi que se calcula directo desde la base
        logico = (int)(posicion / bytes_bloque);
        fisico = a->base + logico;
        accesos = 1;
    }
    else if (d->metodo_asignacion == enlazada){

        //cada bloque pierde 4B por el puntero, hay que recorrer la cadena desde el inicio
        logico = (int)(posicion / (bytes_bloque - tamano_puntero));
        fisico = a->base;
        accesos = 1;

        recorrido = malloc(sizeof(int) * (logico + 1)); //un espacio por cada bloque que se lee

        if (recorrido != NULL) recorrido[0] = fisico;

        for (int i = 0; i < logico; i++){

            fisico = d->bloque[fisico].id_sig_bloque;
            accesos++;

            if (recorrido != NULL) recorrido[i + 1] = fisico;
        }
    }
    else{

        //se lee el bloque indice y desde la tabla se salta al bloque de datos
        logico = (int)(posicion / bytes_bloque);
        fisico = d->bloque[a->base].tabla_index[logico];
        accesos = 2;
    }

    e->accesos_totales += accesos;
    e->consultas++;

    printf("Acceso al archivo %d en la posicion %lld B (bloque logico %d): bloque fisico %d, %d acceso(s)\n",
        a->id, posicion, logico, fisico, accesos);

    if (recorrido != NULL){ //solo en enlazada

        printf("Recorrido de la cadena: ");

        for (int i = 0; i < accesos; i++){

            if (i > 0) printf(" -> ");
            printf("%d", recorrido[i]);
        }

        printf("\n");
        free(recorrido);
    }

    return 1;
}

static double medirFragmentacion(struct Disco *d, struct Estadisticas *e){ //porcentaje de espacio libre que queda fuera del hueco mas grande (solo contigua)

    int huecos = 0;
    int mayor = 0;
    int actual = 0;

    for (int i = 0; i < d->nro_bloques; i++){

        if (d->bloque[i].estado == libre){

            if (actual == 0) huecos++; //empieza un hueco nuevo
            actual++;

            if (actual > mayor) mayor = actual;
        }
        else{

            actual = 0;
        }
    }

    double frag = 0.0;

    //en enlazada e indexada sirve cualquier bloque libre, asi que la fragmentacion externa siempre es 0
    if (d->metodo_asignacion == contigua && d->num_libres > 0){

        frag = (double)(d->num_libres - mayor) / d->num_libres * 100.0;
    }

    e->suma_fragmentacion += frag;
    e->muestras_fragmentacion++;

    if (frag > e->max_fragmentacion) e->max_fragmentacion = frag;

    if (d->metodo_asignacion == contigua){

        printf("Fragmentacion externa: %.2f%% (%d huecos libres, el mayor de %d bloques, %d libres en total)\n",
            frag, huecos, mayor, d->num_libres);
    }
    else{

        printf("Fragmentacion externa: 0.00%% (no aplica, %d huecos libres, %d libres en total)\n",
            huecos, d->num_libres);
    }

    return frag;
}

//datos compartidos entre los hilos, se protegen con el mutex

static struct Disco disco;
static struct Estadisticas est;
static struct Parametros param;

static pthread_mutex_t candado = PTHREAD_MUTEX_INITIALIZER;

static int fin = 0;           //1 cuando la simulacion debe terminar
static int motivo = creado;   //por que termino (sin_espacio o fragmentado)
static time_t inicio;         //para mostrar el segundo en que pasa cada evento

static int seguir(void){ //revisa con el mutex si la simulacion sigue

    pthread_mutex_lock(&candado);
    int sigue = !fin;
    pthread_mutex_unlock(&candado);

    return sigue;
}

static int esperar(int segundos){ //duerme de a un segundo para salir apenas termine la simulacion

    for (int i = 0; i < segundos; i++){

        if (!seguir()) return 0;
        sleep(1);
    }

    return seguir();
}

static void *hiloCreador(void *arg){ //crea un archivo cada 2 segundos desde el inicio

    (void)arg;

    while (1){

        pthread_mutex_lock(&candado);

        if (fin){

            pthread_mutex_unlock(&candado);
            break;
        }

        printf("\n[%lds] ", (long)(time(NULL) - inicio));
        int r = crearArchivo(&disco, &param);
        medirFragmentacion(&disco, &est);

        if (r != creado){ //no se pudo crear, se termina todo

            fin = 1;
            motivo = r;
        }

        pthread_mutex_unlock(&candado);

        if (!esperar(2)) break;
    }

    return NULL;
}

static void *hiloEliminador(void *arg){ //despues de 30 segundos elimina un archivo cada 5 segundos

    (void)arg;

    if (!esperar(30)) return NULL;

    while (1){

        pthread_mutex_lock(&candado);

        if (fin){

            pthread_mutex_unlock(&candado);
            break;
        }

        printf("\n[%lds] ", (long)(time(NULL) - inicio));
        eliminarArchivo(&disco, &est);
        medirFragmentacion(&disco, &est);

        pthread_mutex_unlock(&candado);

        if (!esperar(5)) break;
    }

    return NULL;
}

static void *hiloAccesos(void *arg){ //despues de 30 segundos accede a una posicion logica cada 5 segundos

    (void)arg;

    if (!esperar(30)) return NULL;

    while (1){

        pthread_mutex_lock(&candado);

        if (fin){

            pthread_mutex_unlock(&candado);
            break;
        }

        printf("\n[%lds] ", (long)(time(NULL) - inicio));
        accederPosicion(&disco, &est);

        pthread_mutex_unlock(&candado);

        if (!esperar(5)) break;
    }

    return NULL;
}

static void mostrarEstadisticas(struct Disco *d, struct Estadisticas *e){ //resumen al terminar la simulacion

    int ocupados = d->nro_bloques - d->num_libres;
    int activos = d->archivos_creados - e->archivos_eliminados;

    long long datos_kb = 0; //lo que realmente pesan los archivos que quedaron

    for (int i = 0; i < d->cantidad_archivos_disp; i++){

        if (d->archivo[i].activo) datos_kb += d->archivo[i].tamano;
    }

    long long ocupado_kb = (long long)ocupados * d->tamano_bloques;

    printf("\n========== Estadisticas finales ==========\n");

    if (motivo == fragmentado) printf("Motivo de termino: fragmentacion externa (no hay hueco contiguo suficiente)\n");
    else printf("Motivo de termino: no queda espacio suficiente en el disco\n");

    printf("Tiempo de simulacion: %ld s\n", (long)(time(NULL) - inicio));

    printf("\n-- Utilizacion del disco --\n");
    printf("Bloques totales: %d de %d KB\n", d->nro_bloques, d->tamano_bloques);
    printf("Bloques ocupados: %d (%.2f%%)\n", ocupados, (double)ocupados / d->nro_bloques * 100.0);
    printf("Bloques libres: %d (%.2f%%)\n", d->num_libres, (double)d->num_libres / d->nro_bloques * 100.0);
    printf("Datos de archivos: %lld KB en %lld KB ocupados\n", datos_kb, ocupado_kb); //la diferencia son punteros, indices y espacio sin usar del ultimo bloque

    printf("\n-- Archivos --\n");
    printf("Archivos creados: %d\n", d->archivos_creados);
    printf("Archivos eliminados: %d\n", e->archivos_eliminados);
    printf("Archivos en disco al final: %d\n", activos);

    printf("\n-- Fragmentacion externa --\n");
    printf("Final: ");
    medirFragmentacion(d, e); //ultima medicion, tambien entra al promedio
    printf("Promedio: %.2f%% (%d mediciones)\n", e->suma_fragmentacion / e->muestras_fragmentacion, e->muestras_fragmentacion);
    printf("Maxima: %.2f%%\n", e->max_fragmentacion);

    printf("\n-- Accesos a posiciones logicas --\n");
    printf("Consultas realizadas: %d\n", e->consultas);
    printf("Accesos totales: %d\n", e->accesos_totales);

    if (e->consultas > 0) printf("Promedio de accesos por consulta: %.2f\n", (double)e->accesos_totales / e->consultas);
    else printf("Promedio de accesos por consulta: no hubo consultas (la simulacion termino antes de los 30 s)\n");

    printf("==========================================\n");
}

int main(int argc, char *argv[]){

    struct Parametros p;

    if (!verificar(argc, argv, &p)){
        return 1; //error
    }

    printf("Parametros ingresados exitosamente\n");

    param = p;

    if (!inicializarDisco(&disco, &param)){
        return 1;
    }

    inicializarEstadisticas(&est);
    srand((unsigned)time(NULL));

    const char *metodos[3] = {"contigua", "enlazada", "indexada"};

    printf("Disco de %d MB dividido en %d bloques de %d KB\n", disco.tamano, disco.nro_bloques, disco.tamano_bloques);
    printf("Metodo de asignacion: %s\n", metodos[disco.metodo_asignacion]);
    printf("Archivos entre %d KB y %d KB\n", param.rango_min_kb, param.rango_max_kb);

    inicio = time(NULL);

    pthread_t creador, eliminador, accesos;

    if (pthread_create(&creador, NULL, hiloCreador, NULL) != 0 ||
        pthread_create(&eliminador, NULL, hiloEliminador, NULL) != 0 ||
        pthread_create(&accesos, NULL, hiloAccesos, NULL) != 0){

        fprintf(stderr, "Error: no se pudieron crear los hilos\n");
        liberarDisco(&disco);
        return 1;
    }

    pthread_join(creador, NULL);
    pthread_join(eliminador, NULL);
    pthread_join(accesos, NULL);

    mostrarEstadisticas(&disco, &est);

    liberarDisco(&disco);

    return 0;
}