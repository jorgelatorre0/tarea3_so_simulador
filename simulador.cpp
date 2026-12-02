#include <iostream>
#include <iomanip>
#include <string>
#include <vector>
#include <cstdlib>
#include <ctime>
#include <unistd.h>
using namespace std;

//Simulador de asignación de archivos en disco: contigua, enlazada e indexada

//Constantes

//Valor de bloque libre, o de bloque sin puntero siguiente
#define ninguno -1
//Máximo de bloques que puede tener el disco
#define max_bloques 1000000
//Máximo de archivos que se pueden crear en una simulación
#define max_archivos 100000
//Tamaño en bytes de un puntero (enlazada: puntero al siguiente bloque, indexada: puntero a un bloque)
#define bytes_puntero 4
//Cada cuantos segundos se crea un archivo
#define intervalo_creacion 2
//Segundo desde el cual empiezan las eliminaciones y los accesos
#define inicio_eventos 30
//Cada cuantos segundos se elimina un archivo y se simula un acceso
#define intervalo_eventos 5
//Milisegundos que dura un segundo simulado por defecto (1000 = tiempo real)
#define ms_por_segundo_defecto 1000
//Tamaño máximo de bloque aceptado, en KB
#define max_bloque_kb 1024
//Si el disco tiene hasta esta cantidad de bloques, se dibuja el mapa del disco
#define max_mapa 256
//Bloques que se dibujan por fila del mapa
#define bloques_por_fila 64
//Cantidad máxima de bloques de un archivo que se escriben en pantalla
#define max_bloques_mostrados 20

//Mecanismos de asignación
enum Mecanismo{Contigua, Enlazada, Indexada};

//Resultado de intentar asignar un archivo
enum Asignacion{Asignado, SinEspacio, Fragmentado};

//Un archivo simulado (no existe físicamente), solo se guarda donde está en el disco
struct Archivo{
    //true si el archivo existe (creado y no eliminado)
    bool activo;
    //Tamaño del archivo en KB
    int tam_kb;
    //Bloques de datos del archivo, en orden lógico (el primero tiene el principio del archivo)
    vector<int> bloques;
    //Bloques índice del archivo (solo en indexada), en el orden en que se recorren
    vector<int> indices;
};

//Parámetros de la simulación (se leen al partir y después solo se consultan)

//Mecanismo elegido, cantidad de bloques del disco y tamaño de cada bloque en bytes
static Mecanismo mecanismo;
static int num_bloques;
static int tam_bloque_bytes;
//Rango de tamaños de los archivos en KB
static int tam_min_kb;
static int tam_max_kb;
//Enlazada: bytes de datos que caben en un bloque (el bloque trae un puntero al siguiente)
static int datos_por_bloque_enlazada;
//Indexada: punteros a bloques de datos que caben en un bloque índice (un puntero queda para el siguiente bloque índice)
static int datos_por_indice;
//Milisegundos que dura un segundo simulado
static int ms_por_segundo;

//Estado del disco

//duenio[b] es el archivo que tiene el bloque b, o ninguno si esta libre
static int duenio[max_bloques];
//es_indice[b] es true si el bloque b es un bloque índice (solo para dibujar el mapa)
static bool es_indice[max_bloques];
//siguiente[b] es el puntero guardado dentro del bloque b: en enlazada el siguiente bloque del archivo, en indexada el siguiente bloque índice
static int siguiente[max_bloques];
//Bloques libres que quedan
static int libres;
//Los archivos, el id de un archivo es su posición en este arreglo (se asignan en orden de creación)
static Archivo archivos[max_archivos];

//Estadísticas

//Archivos creados, eliminados y existentes ahora
static int creados = 0;
static int eliminados = 0;
static int activos = 0;
//Accesos simulados: cuantos se hicieron y cuantos accesos a disco costaron en total
static int num_accesos = 0;
static long long total_accesos = 0;
//Registro de la fragmentación externa: máxima, suma y cantidad de mediciones (para el promedio)
static double frag_max = 0;
static double frag_suma = 0;
static int frag_mediciones = 0;

//Utilidades

//Nombre del mecanismo para mostrarlo en pantalla
static const char *nombre_mecanismo(){
    if(mecanismo == Contigua)
      return "contigua";
    if(mecanismo == Enlazada)
      return "enlazada";
    return "indexada";
}

//Cuantos bloques de tamaño "por_bloque" se necesitan para guardar "total" (redondeando hacia arriba)
static long long necesarios(long long total, long long por_bloque){
    return (total + por_bloque - 1) / por_bloque;
}

//Escribe los bloques de una lista separados por "separador". Si son muchos, muestra solo los primeros
static void imprimir_lista(vector<int> &lista, const char *separador){
    int n = lista.size();
    for(int i = 0; i < n && i < max_bloques_mostrados; i++){
        if(i > 0)
          cout << separador;
        cout << lista[i];
    }
    if(n > max_bloques_mostrados)
      cout << separador << "... (" << n << " bloques en total)";
}

//Dibuja el mapa del disco, solo si el disco es pequeño: . libre, # dato, I bloque índice
static void imprimir_mapa(){
    if(num_bloques > max_mapa)
      return;
    cout << "  Mapa del disco (. libre, # dato, I indice):" << endl;
    for(int b = 0; b < num_bloques; b++){
        if(b % bloques_por_fila == 0)
          cout << "  ";
        char c = '.';
        if(duenio[b] != ninguno){
            if(es_indice[b])
              c = 'I';
            else
              c = '#';
        }
        cout << c;
        if((b + 1) % bloques_por_fila == 0 || b == num_bloques - 1)
          cout << endl;
    }
}

//Fragmentación externa

//Recorre el disco buscando huecos (grupos de bloques libres seguidos). Entrega la cantidad de huecos y el tamaño del mayor, y devuelve la fragmentación externa en %: la parte del espacio libre que no cabe en el hueco mayor. Es 0 si todo el espacio libre esta junto
static double calcular_fragmentacion(int &huecos, int &mayor){
    huecos = 0;
    mayor = 0;
    int actual = 0;
    for(int b = 0; b < num_bloques; b++){
        if(duenio[b] == ninguno){
            if(actual == 0)
              huecos++;
            actual++;
            if(actual > mayor)
              mayor = actual;
        }
        else{
            actual = 0;
        }
    }
    if(libres == 0)
      return 0.0;
    return 100.0 * (libres - mayor) / libres;
}

//Muestra el estado del disco y anota la fragmentación externa en el registro. Se llama después de cada creación y eliminación
static void imprimir_estado(){
    int huecos, mayor;
    double frag = calcular_fragmentacion(huecos, mayor);
    frag_suma += frag;
    frag_mediciones++;
    if(frag > frag_max)
      frag_max = frag;
    int ocupados = num_bloques - libres;
    cout << fixed << setprecision(1);
    cout << "  Disco: " << ocupados << "/" << num_bloques << " bloques ocupados (" << 100.0 * ocupados / num_bloques << "%), fragmentación externa: " << frag << "% (huecos: " << huecos << ", hueco mayor: " << mayor << " bloques)" << endl;
    imprimir_mapa();
}

//Asignación de bloques

//Marca el bloque b como ocupado por el archivo id
static void ocupar_bloque(int b, int id, bool indice){
    duenio[b] = id;
    es_indice[b] = indice;
    siguiente[b] = ninguno;
    libres--;
}

//Devuelve el siguiente bloque libre desde "cursor" y avanza el cursor. Solo se llama cuando ya se comprobó que quedan bloques libres suficientes
static int proximo_libre(int &cursor){
    int b = cursor;
    while(duenio[b] != ninguno){
        b++;
    }
    cursor = b + 1;
    return b;
}
//Primer ajuste: busca el primer hueco con n bloques libres seguidos. Devuelve donde empieza, o ninguno si no hay ninguno tan grande
static int buscar_hueco(int n){
    int inicio = 0;
    int largo = 0;
    for(int b = 0; b < num_bloques; b++){
        if(duenio[b] == ninguno){
            if(largo == 0)
              inicio = b;
            largo++;
            if(largo == n)
              return inicio;
        }
        else{
            largo = 0;
        }
    }
    return ninguno;
}

//Contigua: el archivo ocupa n bloques seguidos. Puede fallar por falta de espacio o porque el espacio libre esta partido en huecos chicos (fragmentación externa)
static Asignacion asignar_contigua(int id, Archivo &a, long long bytes){
    long long n = necesarios(bytes, tam_bloque_bytes);
    if(n > libres)
      return SinEspacio;
    int inicio = buscar_hueco((int)n);
    if(inicio == ninguno)
      return Fragmentado;
    for(int i = 0; i < n; i++){
        ocupar_bloque(inicio + i, id, false);
        a.bloques.push_back(inicio + i);
    }
    return Asignado;
}

//Enlazada: cada bloque guarda un puntero al siguiente, así que caben menos datos por bloque. Los bloques pueden estar en cualquier parte del disco, por eso no falla por fragmentación
static Asignacion asignar_enlazada(int id, Archivo &a, long long bytes){
    long long n = necesarios(bytes, datos_por_bloque_enlazada);
    if(n > libres)
      return SinEspacio;
    int cursor = 0;
    for(int i = 0; i < n; i++){
        int b = proximo_libre(cursor);
        ocupar_bloque(b, id, false);
        //El bloque anterior guarda el puntero a este
        if(i > 0)
          siguiente[a.bloques.back()] = b;
        a.bloques.push_back(b);
    }
    return Asignado;
}

//Indexada: los bloques índice guardan los punteros a los bloques de datos. Si un bloque índice no alcanza, se encadena con otro (su último puntero apunta al siguiente bloque índice). Se necesitan los bloques de datos mas los bloques índice
static Asignacion asignar_indexada(int id, Archivo &a, long long bytes){
    long long datos = necesarios(bytes, tam_bloque_bytes);
    long long indices = necesarios(datos, datos_por_indice);
    if(datos + indices > libres)
      return SinEspacio;
    int cursor = 0;
    long long restantes = datos;
    for(int g = 0; g < indices; g++){
        int bi = proximo_libre(cursor);
        ocupar_bloque(bi, id, true);
        //El bloque índice anterior apunta a este
        if(g > 0)
          siguiente[a.indices.back()] = bi;
        a.indices.push_back(bi);
        //Los bloques de datos de este índice
        for(int k = 0; k < datos_por_indice && restantes > 0; k++){
            int b = proximo_libre(cursor);
            ocupar_bloque(b, id, false);
            a.bloques.push_back(b);
            restantes--;
        }
    }
    return Asignado;
}

//Creación, eliminación y acceso a archivos

//Crea un archivo de tamaño aleatorio dentro del rango. Devuelve false si no se pudo guardar (y entonces la simulación termina)
static bool crear_archivo(int segundo){
    if(creados >= max_archivos){
        cout << "[" << segundo << " s] Se alcanzó el máximo de " << max_archivos << " archivos" << endl;
        return false;
    }
    int tam_kb = tam_min_kb + rand() % (tam_max_kb - tam_min_kb + 1);
    int id = creados;
    Archivo &a = archivos[id];
    a.tam_kb = tam_kb;
    a.bloques.clear();
    a.indices.clear();
    long long bytes = (long long)tam_kb * 1024;
    Asignacion r;
    if(mecanismo == Contigua)
      r = asignar_contigua(id, a, bytes);
    else if(mecanismo == Enlazada)
      r = asignar_enlazada(id, a, bytes);
    else
      r = asignar_indexada(id, a, bytes);
    if(r != Asignado){
        cout << "[" << segundo << " s] No se puede almacenar el archivo " << id << " (" << tam_kb << " KB): ";
        if(r == SinEspacio)
          cout << "no hay espacio suficiente en el disco" << endl;
        else
          cout << "hay bloques libres suficientes, pero la fragmentación externa impide asignarlos seguidos" << endl;
        return false;
    }
    a.activo = true;
    creados++;
    activos++;
    cout << "[" << segundo << " s] Archivo " << id << " creado: " << tam_kb << " KB, " << a.bloques.size() << " bloques de datos";
    if(mecanismo == Indexada)
      cout << " + " << a.indices.size() << " bloques indice";
    cout << endl;
    if(mecanismo == Indexada){
        cout << "  Bloques indice: ";
        imprimir_lista(a.indices, " ");
        cout << endl;
    }
    cout << "  Bloques de datos: ";
    if(mecanismo == Enlazada)
      imprimir_lista(a.bloques, " -> ");
    else
      imprimir_lista(a.bloques, " ");
    cout << endl;
    return true;
}

//Elige al azar uno de los archivos que existen (se llama solo si hay al menos uno)
static int elegir_activo(){
    int k = rand() % activos;
    for(int i = 0; i < creados; i++){
        if(archivos[i].activo){
            if(k == 0)
              return i;
            k--;
        }
    }
    return ninguno;
}

//Elimina un archivo al azar y libera sus bloques
static void eliminar_archivo(int segundo){
    if(activos == 0){
        cout << "[" << segundo << " s] No hay archivos que eliminar" << endl;
        return;
    }
    int id = elegir_activo();
    Archivo &a = archivos[id];
    int liberados = a.bloques.size() + a.indices.size();
    for(size_t i = 0; i < a.bloques.size(); i++){
        int b = a.bloques[i];
        duenio[b] = ninguno;
        es_indice[b] = false;
        siguiente[b] = ninguno;
        libres++;
    }
    for(size_t i = 0; i < a.indices.size(); i++){
        int b = a.indices[i];
        duenio[b] = ninguno;
        es_indice[b] = false;
        siguiente[b] = ninguno;
        libres++;
    }
    //Se suelta la memoria de las listas
    vector<int>().swap(a.bloques);
    vector<int>().swap(a.indices);
    a.activo = false;
    activos--;
    eliminados++;
    cout << "[" << segundo << " s] Archivo " << id << " eliminado (" << a.tam_kb << " KB): se liberan " << liberados << " bloques" << endl;
}

//Simula el acceso a una posición lógica (un byte) de un archivo al azar. Localiza el bloque según el mecanismo y cuenta cuantos bloques hay que leer del disco para llegar a el
static void acceder_archivo(int segundo){
    if(activos == 0){
        cout << "[" << segundo << " s] No hay archivos a los que acceder" << endl;
        return;
    }
    int id = elegir_activo();
    Archivo &a = archivos[id];
    long long bytes = (long long)a.tam_kb * 1024;
    long long pos = (long long)rand() % bytes;
    long long k;
    long long accesos;
    cout << "[" << segundo << " s] Acceso al byte " << pos << " del archivo " << id << " (" << a.tam_kb << " KB), ";
    if(mecanismo == Contigua){
        //El directorio tiene el bloque inicial, el bloque buscado se calcula directo: 1 acceso
        k = pos / tam_bloque_bytes;
        accesos = 1;
        cout << "bloque lógico " << k << " -> bloque físico " << a.bloques[k] << endl;
    }
    else if(mecanismo == Enlazada){
        //Hay que recorrer la lista desde el primer bloque, siguiendo un puntero por bloque
        k = pos / datos_por_bloque_enlazada;
        accesos = k + 1;
        cout << "bloque lógico " << k << " -> bloque físico " << a.bloques[k] << " (se recorre la lista desde el bloque " << a.bloques[0] << ")" << endl;
    }
    else{
        //Hay que leer los bloques índice hasta el que apunta al bloque buscado, y después el bloque de datos
        k = pos / tam_bloque_bytes;
        long long j = k / datos_por_indice;
        accesos = (j + 1) + 1;
        cout << "bloque lógico " << k << " -> bloque físico " << a.bloques[k] << " (apuntado por el bloque indice " << a.indices[j] << ")" << endl;
    }
    cout << "  Accesos a disco necesarios: " << accesos << endl;
    num_accesos++;
    total_accesos += accesos;
}

//Estadísticas finales

static void imprimir_estadisticas(int segundo){
    int ocupados = num_bloques - libres;
    int huecos, mayor;
    double frag = calcular_fragmentacion(huecos, mayor);
    //Espacio que se gasta en punteros o bloques índice, según el mecanismo
    long long bloques_indice = 0;
    long long bloques_con_puntero = 0;
    for(int i = 0; i < creados; i++){
        if(archivos[i].activo){
            bloques_indice += archivos[i].indices.size();
            bloques_con_puntero += archivos[i].bloques.size();
        }
    }
    cout << endl;
    cout << "===== Estadísticas finales =====" << endl;
    cout << fixed << setprecision(1);
    cout << "Mecanismo de asignación: " << nombre_mecanismo() << endl;
    cout << "Tiempo simulado: " << segundo << " segundos" << endl;
    cout << "Utilización del disco: " << ocupados << " de " << num_bloques << " bloques ocupados (" << 100.0 * ocupados / num_bloques << "%), " << libres << " libres" << endl;
    if(mecanismo == Indexada)
      cout << "  Bloques usados solo como índice: " << bloques_indice << endl;
    if(mecanismo == Enlazada)
      cout << "  Bytes usados en punteros: " << bloques_con_puntero * bytes_puntero << " (" << bytes_puntero << " por bloque)" << endl;
    cout << "Archivos creados: " << creados << endl;
    cout << "Archivos eliminados: " << eliminados << endl;
    cout << "Archivos que quedan en el disco: " << activos << endl;
    cout << "Fragmentación externa final: " << frag << "% (huecos: " << huecos << ", hueco mayor: " << mayor << " bloques)" << endl;
    if(frag_mediciones > 0)
      cout << "Fragmentación externa máxima: " << frag_max << "%, promedio: " << frag_suma / frag_mediciones << "%" << endl;
    if(num_accesos > 0)
      cout << "Accesos simulados: " << num_accesos << ", promedio de accesos a disco para localizar un bloque: " << (double)total_accesos / num_accesos << endl;
    else
      cout << "Accesos simulados: 0 (la simulación terminó antes de los " << inicio_eventos << " segundos)" << endl;
}

//Lectura de los datos de entrada

//Pide por teclado el tamaño del disco, el tamaño de bloque, el mecanismo y el rango de tamaños de archivo. Devuelve false si algún dato no es válido
static bool leer_datos(){
    int disco_mb, bloque_kb;
    string nombre;
    cout << "Tamaño del disco (MB): ";
    cin >> disco_mb;
    cout << "Tamaño de cada bloque (KB): ";
    cin >> bloque_kb;
    cout << "Mecanismo de asignación (contigua, enlazada o indexada): ";
    cin >> nombre;
    cout << "Tamaño mínimo de los archivos (KB): ";
    cin >> tam_min_kb;
    cout << "Tamaño máximo de los archivos (KB): ";
    cin >> tam_max_kb;
    //Si algo no era un número, o faltó un dato, la lectura falló
    if(cin.fail()){
        cout << "Error: dato de entrada invalido" << endl;
        return false;
    }
    if(disco_mb <= 0 || bloque_kb <= 0){
        cout << "Error: el tamaño del disco y el del bloque deben ser positivos" << endl;
        return false;
    }
    if(bloque_kb > max_bloque_kb){
        cout << "Error: el tamaño de bloque no puede ser mayor que " << max_bloque_kb << " KB" << endl;
        return false;
    }
    if(nombre == "contigua")
      mecanismo = Contigua;
    else if(nombre == "enlazada")
      mecanismo = Enlazada;
    else if(nombre == "indexada")
      mecanismo = Indexada;
    else{
        cout << "Error: mecanismo desconocido: " << nombre << " (debe ser contigua, enlazada o indexada)" << endl;
        return false;
    }
    if(tam_min_kb <= 0 || tam_max_kb < tam_min_kb){
        cout << "Error: el rango de tamaños debe ser positivo y con minimo <= maximo" << endl;
        return false;
    }
    //Bloques del disco (se calcula con long long para que no se desborde)
    long long bloques = (long long)disco_mb * 1024 / bloque_kb;
    if(bloques < 1){
        cout << "Error: el bloque es mas grande que el disco" << endl;
        return false;
    }
    if(bloques > max_bloques){
        cout << "Error: el disco tendría " << bloques << " bloques y el maximo es " << max_bloques << ", usa bloques mas grandes o un disco mas chico" << endl;
        return false;
    }
    num_bloques = (int)bloques;
    tam_bloque_bytes = bloque_kb * 1024;
    datos_por_bloque_enlazada = tam_bloque_bytes - bytes_puntero;
    datos_por_indice = tam_bloque_bytes / bytes_puntero - 1;
    return true;
}

int main(int argc, char *argv[]){
    //Se invoca como: ./simulador [ms_por_segundo] [semilla]
    if(argc > 3){
        cout << "Uso: " << argv[0] << " [ms_por_segundo] [semilla]" << endl;
        return 1;
    }
    ms_por_segundo = ms_por_segundo_defecto;
    unsigned int semilla = (unsigned int)time(NULL);
    if(argc >= 2)
      ms_por_segundo = atoi(argv[1]);
    if(argc == 3)
      semilla = (unsigned int)atoi(argv[2]);
    if(ms_por_segundo < 0){
        cout << "Error: ms_por_segundo no puede ser negativo" << endl;
        return 1;
    }
    if(!leer_datos())
      return 1;
    srand(semilla);

    //Disco vacío: todos los bloques libres
    for(int b = 0; b < num_bloques; b++){
        duenio[b] = ninguno;
        es_indice[b] = false;
        siguiente[b] = ninguno;
    }
    libres = num_bloques;
    for(int i = 0; i < max_archivos; i++){
        archivos[i].activo = false;
    }

    cout << endl;
    cout << "Simulación: disco de " << num_bloques << " bloques de " << tam_bloque_bytes / 1024 << " KB, mecanismo " << nombre_mecanismo() << ", archivos de " << tam_min_kb << " a " << tam_max_kb << " KB" << endl;
    if(mecanismo == Enlazada)
      cout << "Cada bloque guarda " << datos_por_bloque_enlazada << " bytes de datos y un puntero de " << bytes_puntero << " bytes" << endl;
    if(mecanismo == Indexada)
      cout << "Cada bloque índice guarda " << datos_por_indice << " punteros a datos y un puntero al siguiente bloque índice" << endl;
    cout << "Semilla: " << semilla << endl;
    cout << endl;

    //Ciclo principal: cada vuelta es un segundo simulado
    int segundo = 0;
    while(true){
        //Cada 2 segundos se crea un archivo. Si no cabe, termina la simulación
        if(segundo % intervalo_creacion == 0){
            if(!crear_archivo(segundo))
              break;
            imprimir_estado();
        }
        //Desde los 30 segundos, cada 5 se elimina un archivo y se simula un acceso
        if(segundo >= inicio_eventos && segundo % intervalo_eventos == 0){
            eliminar_archivo(segundo);
            imprimir_estado();
            acceder_archivo(segundo);
        }
        usleep(ms_por_segundo * 1000);
        segundo++;
    }
    cout << "Se finaliza la simulación" << endl;
    imprimir_estadisticas(segundo);
    return 0;
}
