#VERTEX
void main() {
    gl_Position = u_vp_matrix * u_model_matrix * vec4(v_position, 1.0);
}

#FRAGMENT

uniform vec4 u_cellLineCol = vec4(0.9f);
uniform vec4 u_subCellLineCol = vec4(0.7f);

uniform float u_cellSize = 0.005f;
uniform float u_subCellSize = 0.001f;

uniform float u_cellLineWidth = 0.03f;
uniform float u_subCellLineWidth = 0.02f; 

float near = 0.1f;
float far = 100.f;

float linearizeDepth(float depth) 
{
    float z = depth * 2.0 - 1.0;  
    return (2.0 * near * far) / (far + near - z * (far - near));	
}

void main() {

    float dist_to_frag = (linearizeDepth(gl_FragCoord.z) / far);

    float cell_width    = u_cellLineWidth    * dist_to_frag;
    float subcell_width = u_subCellLineWidth * dist_to_frag;


    if(fract(v_uv.x / u_cellSize) < cell_width || fract(v_uv.y / u_cellSize) < cell_width) {
     
        fragCol = u_cellLineCol * (1.0f - (dist_to_frag));
    
    }
    else if(fract(v_uv.x / u_subCellSize) < subcell_width || fract(v_uv.y / u_subCellSize) < subcell_width) {
     
        fragCol = u_subCellLineCol * (1.0f - (dist_to_frag));
    
    }
    else {

        fragCol = vec4(0);//vec4(vec3(dist_to_frag), 1);
    
    }
}