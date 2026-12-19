#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
                           float estoque[5][8];
                           char produto[5][8]={"arroz","farinha","batata","cebola","alho"};
                           char item[8][45]={ "col1-quantidade mercadoria compra ou venda",
                                                      "col2-preco unitario da mercadoria",
                                                      "col3-1 compra e 0 venda",
                                                      "col4-quantidade estprod.estoque",
                                                      "col5-preco medio",
                                                      "col6-vr estoque(qt estoque x pr medio)",
                                                      "col7-preco venda = pr medio mais 20%",
                                                      "col8-total faturado venda" };
} ctrest;



int salvadados(ctrest *estprod)
{
            FILE *fp;
            int i, j;
            char s[10];
            fp = fopen("produtos.txt", "w");
//            while(fgets(s, sizeof(s), stdin) != NULL)  { //o fgets est� lendo do console (stdin)
           for(j=0;j<5;j++)
           {
             fprintf(fp,"%s\n", estprod->produto[j]);
             for(i=0;i<8;i++)
             {
              //converte estprod->estoque[j][i] to s
              fprintf(fp,"%f\n", estprod->estoque[j][i]);
//            printf("%d",sizeof(estprod->estoque[j][i]));
            }
          }

        fflush(stdin);
        fclose(fp);
        return 0;
}

int salvadadosbin(ctrest *estprod)
{
            FILE *fp;
            int i, j, eof_ctrl;
            char s[10];
            fp = fopen("produtos.bin", "w+b");
            fwrite(&estprod,sizeof(ctrest),1,fp);
            fflush(stdin);
            fclose(fp);
            return 0;
}

int carregadados(ctrest *estprod)
{
            FILE *fp;
            char s[10];
            int i=0, j=0;
//          printf("%d",sizeof(estprod->estoque[i][j]));
            fp = fopen("produtos.txt", "r");
            if (fp == NULL)
                {
                  printf("Arquivo Inexistente\n");
                } else
                    {
// 		   while ((fgets(s, sizeof(s), fp)) != NULL)
	          for(j=0;j<5;j++)
                              {
                                fgets(s, sizeof(s), fp);
                                if(strlen(s) < 3)  fgets(s, sizeof(s), fp);
                                printf("produto numero %i%s\n",j,s);
                                strcpy(estprod->produto[j],s);
                                printf("%s\n",estprod->produto[j]);
                                    for(i=0;i<8;i++)
                                          {
                                           fgets(s, sizeof(s), fp);
                                           if(strlen(s) < 3)
                                              { i--;
                                               printf("%d\n",strlen(s));
                                              }   else {
                                                          printf("%d\n",strlen(s));
		                              estprod->estoque[j][i] = atof(s);
                                                          printf("%f\n",estprod->estoque[j][i]);
             		                             }
                                           }
                              }
                    }
	fflush(stdin);
	fclose(fp);
             return 0;

}

int carregadadosbin(ctrest *estprod)
{

            FILE *fp;
            int i, j, eof_ctrl;
            char s[10];
            fp = fopen("produtos.bin", "rb");

//        fwrite(void * estprod, size_t tamanho, size_t numero_itens, FILE * fluxo);
        fread(&estprod,sizeof(ctrest),1,fp);
        fflush(stdin);
        fclose(fp);
        return 0;
}

void compraprod(ctrest *estprod, int *achou)
	{
	int linha = *achou;
	int coluna;
	printf("valor de achou eh %i \n",linha);
	//printf("Numero recebido na funcao = %f \n", compra[2][3]);  //vr rec na fun��o
	//printf("proximo Numero recebido na funcao = %f \n", compra[3][3]);  //vr rec na fun��o
				     		   // atribui valor 20 ao par�metro

	//	    for ( coluna = 0; coluna <= 7; coluna++ )
	                     {
	//                     printf("entre com  a %s de %s\n", estprod.item[coluna],estprod.produto[linha]);
	//                     printf("item %s e  %s /n",estprod.item[coluna], estprod.produto[linha]);
	//                   scanf("%f",&compra[linha][coluna]);
	//                  printf("%f\n"compra[linha][coluna]);
	                     }

	fflush(stdin);
	}


 int main()
{

ctrest estprod;
char nomeproduto[8];
int lin, col, i, achou, op; // �ndice para linha  e coluna e entrada switch
printf("%d",sizeof(estprod));

do{

printf("entre com a opcao \n");
printf("%50 -> 0 carrega pelo teclado\n");
printf("%50 -> 1 carrega do arquivo produtos.txt\n");
printf("%50 -> 7 carrega do arquivo produtos.bin\n");
printf("%50 -> 2 compra \n");
printf("%50 -> 3 venda  \n");
printf("%50 -> 4 salva para produtos.txt \n");
printf("%50 -> 8 salva para produtos.bin  \n");
printf("%50 -> 5 lista  \n");
printf("%50 -> 6 zerar movimento \n");
printf("%50 -> 9 sai    \n");

scanf("%i", &op);
switch( op )
 {

 case 0:
	 // carrega valores inicial pelo teclado
	 for ( lin = 0; lin <= 4; lin++ )
	           {
	           for ( col = 0; col <= 7; col++ )
                     {
                     printf("entre com  a %s de %s\n", estprod.item[col],estprod.produto[lin]);
                     scanf("%f",&estprod.estoque[lin][col]);
                     printf("%f\n",estprod.estoque[lin][col]);
                     }
	           }
              fflush(stdin);
	break;

case 1:
// carrega do arquivo produtos.txt
 for ( lin = 0; lin <= 4; lin++ )
       {
          for ( col = 0; col <= 7; col++ )
              {
               estprod.estoque[lin][col]=0;
               }
       }
if(carregadados(&estprod)==0) printf("arquivo de dados carregados com sucesso\n");
else printf("erro no carregamento do arquivo de dados\n");

fflush(stdin);
break;

case 2:
case 3:
	// trecho do c�digo para compra
             i=0;
             achou = 9;
             system("cls");
             printf("entre com nome do produto comprado    \n");
             scanf("%s",&nomeproduto);
            do {
                if (i==5)
                      {
                       printf("entre com nome do produto comprado    \n");
                       scanf("%s",&nomeproduto);
                      }
                for (i=0;i<=5;i++)
                     {
                          if (strcmp(nomeproduto,estprod.produto[i])==0) achou = i;
                     }
               } while (achou ==9);

               lin = achou;

	 // trecho do c�digo de entrada dos dados da compra ou da venda

               for ( col = 0; col <= 2; col++ )
                     {
                     printf("entre com  a %s de %s\n", estprod.item[col],estprod.produto[lin]);
                     scanf("%f",&estprod.estoque[lin][col]);
                      }

                     if(estprod.estoque[lin][2]==!0.0)
                                     {
                                                // trecho do c�digo calcula e atualiza preco medio
                                                estprod.estoque[lin][4] = (estprod.estoque[lin][3] * estprod.estoque[lin][4] + estprod.estoque[lin][0] * estprod.estoque[lin][1])  / (estprod.estoque[lin][0] + estprod.estoque[lin][3]);
                                                printf("%f novo preco medio\n",estprod.estoque[lin][4]);

                                               // trecho de atualizacoes da compra
                                                  estprod.estoque[lin][3] = estprod.estoque[lin][3] + estprod.estoque[lin][0];
                                                  printf("%f nova quantidade em estprod.estoque \n",estprod.estoque[lin][3]);

                                               // trecho de atualizacoes do valor do estprod.estoque
                                                  estprod.estoque[lin][5] = estprod.estoque[lin][3] * estprod.estoque[lin][4];
                                                  printf("%f novo valor de estprod.estoque \n",estprod.estoque[lin][5]);

                                               // trecho de atualizacoes do valor do preco de venda
                                                  estprod.estoque[lin][6] = estprod.estoque[lin][4] * 1.2;
                                                  printf("%f novo valor de preco de venda \n",estprod.estoque[lin][6]);

                                                fflush(stdin);
	                                  break;

                                                fflush(stdin);
	                                  break;

                                    }
                                      else {

                                                  // trecho de atualizacoes da venda
                                                  estprod.estoque[lin][3] = estprod.estoque[lin][3] - estprod.estoque[lin][0];
                                                  printf("%f nova quantidade em estprod.estoque \n",estprod.estoque[lin][3]);

                                               // trecho de atualizacoes do valor do estprod.estoque
                                                  estprod.estoque[lin][5] = estprod.estoque[lin][3] * estprod.estoque[lin][4];
                                                  printf("%f novo valor de estprod.estoque \n",estprod.estoque[lin][5]);

                                              // trecho de atualizacoes do faturamento
                                                  estprod.estoque[lin][7] = estprod.estoque[lin][7] + estprod.estoque[lin][0] * estprod.estoque[lin][1];
                                                  printf("%f novo valor de faturamento \n",estprod.estoque[lin][7]);

                                              }


//chamada da fun��o
            fflush(stdin);
            break;


case 4:

if(salvadados(&estprod)==0) printf("arquivo salvo com sucesso\n");
else printf("erro no salvamento do arquivo\n");

fflush(stdin);
break;

case 5:
	// trecho do c�digo
for ( lin = 0; lin <= 4; lin++ )
          {
          printf("[%7s] ", estprod.produto[lin]);
          for ( col = 0; col  <= 7; col++ )
                      {
                        printf(" l%dc%d ", lin, col);
                        printf("%6.2f",estprod.estoque[lin][col]);
                      }
         printf("\n");
         }
fflush(stdin);
break;

case 6:
// zerar ou inicializar movimento
 for ( lin = 0; lin <= 4; lin++ )
       {
          for ( col = 0; col <= 7; col++ )
              {
               estprod.estoque[lin][col]=0;
               }
       }
              fflush(stdin);
	break;


case 7:
// carrega do arquivo produtos.bin
 for ( lin = 0; lin <= 4; lin++ )
       {
          for ( col = 0; col <= 7; col++ )
              {
               estprod.estoque[lin][col]=0;
               }
       }
if(carregadadosbin(&estprod)==0) printf("arquivo de dados carregados com sucesso\n");
else printf("erro no carregamento do arquivo de dados\n");

fflush(stdin);
break;

case 8:

if(salvadadosbin(&estprod)==0) printf("arquivo salvo com sucesso\n");
else printf("erro no salvamento do arquivo\n");

fflush(stdin);
break;

case 9:
              fflush(stdin);
break;

default:
	// trecho do c�digo
	printf("opcao invalida\n");
              fflush(stdin);
break;
}
} while (op != 9);
printf("programa terminado opcao 9 digitada\n");
system("pause"); // n�o permite que a janela prompt feche
return 0;
}